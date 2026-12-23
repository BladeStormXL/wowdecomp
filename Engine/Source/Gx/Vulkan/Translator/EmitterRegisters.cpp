#include <algorithm>
#include <bit>
#include "Engine/Source/Gx/Vulkan/Translator/Emitter.h"

namespace GxVk::ShaderModel {

using enum spv::Op;

Emitter::Id Emitter::TexRegister(uint32_t number) {
    Id& variable = this->m_texRegisters[number];

    if (!variable) {
        variable = this->m_w.LocalVariable(this->m_ptrFunctionVec4, this->Vec4(0, 0, 0, 0));
    }

    return variable;
}

void Emitter::SnapshotForPair(const Instruction& first, const Instruction& second) {
    if (!first.hasDestination) {
        return;
    }

    const Register& written = first.destination.reg;
    const bool temp = written.type == RegisterType::Temp;
    const bool texRegister = written.type == RegisterType::Address && this->m_program.minor < 4;

    if (!temp && !texRegister) {
        return;
    }

    for (uint32_t i = 0; i < second.sourceCount; i++) {
        const Register& read = second.sources[i].reg;

        if (read.type == written.type && read.number == written.number && !this->m_snapshot.count(RegisterKey(read))) {
            const Id variable = temp ? this->TempVariable(read.number) : this->TexRegister(read.number);
            this->m_snapshot[RegisterKey(read)] = this->m_w.Op(OpLoad, this->m_vec4, { variable });
        }
    }
}

Emitter::Id Emitter::RegisterFile() {
    return this->m_registerFile;
}

Emitter::Id Emitter::FloatRegister(uint32_t number, const Source* relative) {
    constexpr uint32_t ALIGNED = static_cast<uint32_t>(spv::MemoryAccessMask::Aligned);

    if (!relative) {
        const auto def = this->m_floatDefs.find(number);

        if (def != this->m_floatDefs.end()) {
            const Id parts[] = { this->m_w.ConstFloat(std::bit_cast<float>(def->second[0])), this->m_w.ConstFloat(std::bit_cast<float>(def->second[1])),
                this->m_w.ConstFloat(std::bit_cast<float>(def->second[2])), this->m_w.ConstFloat(std::bit_cast<float>(def->second[3])) };
            return this->m_w.ConstComposite(this->m_vec4, parts);
        }

        if (number >= GXVK_FLOAT_REGISTERS) {
            this->Refuse("a float register above c255");
            return this->Vec4(0, 0, 0, 0);
        }

        this->m_out.floatRows = std::max(this->m_out.floatRows, number + 1);
        this->m_out.floatReads[number / 64] |= 1ull << (number % 64);
        const Id element = this->m_w.Op(OpAccessChain, this->m_ptrFileVec4, { this->RegisterFile(), this->m_w.ConstInt(0), this->m_w.ConstInt(static_cast<int32_t>(number)) });
        return this->m_w.Op(OpLoad, this->m_vec4, { element, ALIGNED, 16 });
    }

    // c[number + a0.<component>] or c[number + aL], clamped to the file.
    Id offset = 0;

    if (relative->relativeReg.type == RegisterType::Loop) {
        const Id loopRegister = this->LoopRegister();

        if (!loopRegister) {
            this->Refuse("aL read outside a loop");
            return this->Vec4(0, 0, 0, 0);
        }

        offset = this->m_w.Op(OpLoad, this->m_int, { loopRegister });
    } else if (relative->relativeReg.type == RegisterType::Address) {
        const Id address = this->m_w.Op(OpLoad, this->m_ivec4, { this->AddressVariable() });
        offset = this->m_w.Op(OpCompositeExtract, this->m_int, { address, relative->relativeComponent });
    } else {
        this->Refuse("a relative address that is neither a0 nor aL");
        return this->Vec4(0, 0, 0, 0);
    }

    const Id sum = this->m_w.Op(OpIAdd, this->m_int, { offset, this->m_w.ConstInt(static_cast<int32_t>(number)) });
    const Id index = this->m_w.Glsl(GLSLstd450SClamp, this->m_int, { sum, this->m_w.ConstInt(0), this->m_w.ConstInt(GXVK_FLOAT_REGISTERS - 1) });
    this->m_out.floatRows = GXVK_FLOAT_REGISTERS;
    const Id element = this->m_w.Op(OpAccessChain, this->m_ptrFileVec4, { this->RegisterFile(), this->m_w.ConstInt(0), index });
    Id value = this->m_w.Op(OpLoad, this->m_vec4, { element, ALIGNED, 16 });

    // A register the program defines itself is its own value, also when indexed.
    for (const auto& [defined, words] : this->m_floatDefs) {
        const Id hit = this->m_w.Op(OpIEqual, this->m_bool, { index, this->m_w.ConstInt(static_cast<int32_t>(defined)) });
        value = this->m_w.Op(OpSelect, this->m_vec4, { hit, this->FloatRegister(defined, nullptr), value });
    }

    return value;
}

Emitter::Id Emitter::IntRegister(uint32_t number) {
    const auto def = this->m_intDefs.find(number);

    if (def != this->m_intDefs.end()) {
        const Id parts[] = { this->m_w.ConstInt(def->second[0]), this->m_w.ConstInt(def->second[1]), this->m_w.ConstInt(def->second[2]), this->m_w.ConstInt(def->second[3]) };
        return this->m_w.ConstComposite(this->m_ivec4, parts);
    }

    if (number >= 16) {
        this->Refuse("an integer register above i15");
        return this->m_w.ConstNull(this->m_ivec4);
    }

    const Id element = this->m_w.Op(OpAccessChain, this->m_ptrFileIVec4, { this->RegisterFile(), this->m_w.ConstInt(1), this->m_w.ConstInt(static_cast<int32_t>(number)) });
    return this->m_w.Op(OpLoad, this->m_ivec4, { element, static_cast<uint32_t>(spv::MemoryAccessMask::Aligned), 16 });
}

Emitter::Id Emitter::BoolRegister(uint32_t number) {
    const auto def = this->m_boolDefs.find(number);

    if (def != this->m_boolDefs.end()) {
        return this->m_w.ConstBool(def->second);
    }

    if (number >= 16) {
        this->Refuse("a boolean register above b15");
        return this->m_w.ConstBool(false);
    }

    const Id element = this->m_w.Op(OpAccessChain, this->m_ptrFileUint, { this->RegisterFile(), this->m_w.ConstInt(2), this->m_w.ConstInt(static_cast<int32_t>(number)) });
    const Id word = this->m_w.Op(OpLoad, this->m_uint, { element, static_cast<uint32_t>(spv::MemoryAccessMask::Aligned), 4 });
    return this->m_w.Op(OpINotEqual, this->m_bool, { word, this->m_w.ConstUint(0) });
}

Emitter::Id Emitter::TempVariable(uint32_t number) {
    Id& variable = this->m_temps[number];

    if (!variable) {
        variable = this->m_w.LocalVariable(this->m_ptrFunctionVec4, this->Vec4(0, 0, 0, 0));
    }

    return variable;
}

Emitter::Id Emitter::AddressVariable() {
    if (!this->m_address) {
        this->m_address = this->m_w.LocalVariable(this->m_ptrFunctionIVec4, this->m_w.ConstNull(this->m_ivec4));
    }

    return this->m_address;
}

Emitter::Id Emitter::LoopRegister() const {
    for (auto it = this->m_constructs.rbegin(); it != this->m_constructs.rend(); ++it) {
        if (it->loop && it->loopRegister) {
            return it->loopRegister;
        }
    }

    return 0;
}

} // namespace GxVk::ShaderModel
