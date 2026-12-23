#include <algorithm>
#include <bit>
#include "engine/graphics/device/shader-translator/Emitter.h"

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

void Emitter::FindBones() {
    constexpr uint32_t ALIGNED = static_cast<uint32_t>(spv::MemoryAccessMask::Aligned);
    constexpr spv::StorageClass BUFFER = spv::StorageClass::PhysicalStorageBuffer;

    const Id rows = this->m_w.TypeRuntimeArray(this->m_vec4);
    this->m_w.Decorate(rows, spv::Decoration::ArrayStride, { 16 });
    const Id bones = this->m_w.TypeStruct({ rows });
    this->m_w.Decorate(bones, spv::Decoration::Block);
    this->m_w.MemberDecorate(bones, 0, spv::Decoration::Offset, { 0 });
    this->m_w.Name(bones, "Bones");
    const Id bonesPointer = this->m_w.TypePointer(BUFFER, bones);

    const Id numbers = this->m_w.TypeRuntimeArray(this->m_uint);
    this->m_w.Decorate(numbers, spv::Decoration::ArrayStride, { 4 });
    const Id instances = this->m_w.TypeStruct({ numbers });
    this->m_w.Decorate(instances, spv::Decoration::Block);
    this->m_w.MemberDecorate(instances, 0, spv::Decoration::Offset, { 0 });
    this->m_w.Name(instances, "Instances");
    const Id instancesPointer = this->m_w.TypePointer(BUFFER, instances);

    // BonePlaces lies over a register of the file.
    const Id places = this->m_w.TypeStruct({ bonesPointer, instancesPointer });
    this->m_w.Decorate(places, spv::Decoration::Block);
    this->m_w.MemberDecorate(places, 0, spv::Decoration::Offset, { 16 * GXVK_BONE_REGISTER });
    this->m_w.MemberDecorate(places, 1, spv::Decoration::Offset, { 16 * GXVK_BONE_REGISTER + 8 });
    this->m_w.Name(places, "BonePlaces");
    const Id file = this->m_w.Op(OpBitcast, this->m_w.TypePointer(BUFFER, places), { this->m_registerFile });
    const Id bonesField = this->m_w.Op(OpAccessChain, this->m_w.TypePointer(BUFFER, bonesPointer), { file, this->m_w.ConstInt(0) });
    this->m_boneRows = this->m_w.Op(OpLoad, bonesPointer, { bonesField, ALIGNED, 16 });
    const Id instancesField = this->m_w.Op(OpAccessChain, this->m_w.TypePointer(BUFFER, instancesPointer), { file, this->m_w.ConstInt(1) });
    const Id table = this->m_w.Op(OpLoad, instancesPointer, { instancesField, ALIGNED, 8 });

    const Id instance = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::Input, this->m_int), spv::StorageClass::Input);
    this->m_w.Decorate(instance, spv::Decoration::BuiltIn, { static_cast<uint32_t>(spv::BuiltIn::InstanceIndex) });
    this->m_interface.push_back(instance);
    const Id index = this->m_w.Op(OpLoad, this->m_int, { instance });
    const Id record = this->m_w.Op(OpAccessChain, this->m_w.TypePointer(BUFFER, this->m_uint), { table, this->m_w.ConstInt(0), index });
    const Id first = this->m_w.Op(OpBitcast, this->m_int, { this->m_w.Op(OpLoad, this->m_uint, { record, ALIGNED, 4 }) });
    this->m_firstBoneRow = this->m_w.Op(OpIMul, this->m_int, { first, this->m_w.ConstInt(GXVK_BONE_ROWS) });
    this->m_out.floatRows = GXVK_BONE_REGISTER + 1;
}

Emitter::Id Emitter::BoneRow(uint32_t number, Id offset) {
    constexpr uint32_t ALIGNED = static_cast<uint32_t>(spv::MemoryAccessMask::Aligned);

    Id row = this->m_firstBoneRow;

    if (offset) {
        row = this->m_w.Op(OpIAdd, this->m_int, { row, offset });
    }

    if (number != GXVK_BONE_REGISTER) {
        row = this->m_w.Op(OpIAdd, this->m_int, { row, this->m_w.ConstInt(static_cast<int32_t>(number - GXVK_BONE_REGISTER)) });
    }

    const Id element = this->m_w.Op(OpAccessChain, this->m_ptrFileVec4, { this->m_boneRows, this->m_w.ConstInt(0), row });
    return this->m_w.Op(OpLoad, this->m_vec4, { element, ALIGNED, 16 });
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

        if (this->InBoneBuffer(number)) {
            return this->BoneRow(number, 0);
        }

        if (!this->m_firstBoneRow || number < GXVK_BONE_REGISTER) {
            this->m_out.floatRows = std::max(this->m_out.floatRows, number + 1);
        }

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

    // A register the program defines among the bones is not looked for: none of those that draw models has one.
    if (this->InBoneBuffer(number)) {
        return this->BoneRow(number, offset);
    }

    if (this->m_firstBoneRow && number >= GXVK_BONE_REGISTERS_END) {
        this->Refuse("a relative address above the bones");
    }

    const uint32_t rows = this->m_firstBoneRow ? GXVK_BONE_REGISTER : GXVK_FLOAT_REGISTERS;
    const Id sum = this->m_w.Op(OpIAdd, this->m_int, { offset, this->m_w.ConstInt(static_cast<int32_t>(number)) });
    const Id index = this->m_w.Glsl(GLSLstd450SClamp, this->m_int, { sum, this->m_w.ConstInt(0), this->m_w.ConstInt(static_cast<int32_t>(rows) - 1) });
    this->m_out.floatRows = std::max(this->m_out.floatRows, rows);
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
    }

    // Nobody sets the integer registers.
    return this->m_w.ConstNull(this->m_ivec4);
}

Emitter::Id Emitter::BoolRegister(uint32_t number) {
    const auto def = this->m_boolDefs.find(number);

    if (def != this->m_boolDefs.end()) {
        return this->m_w.ConstBool(def->second);
    }

    if (number >= 16) {
        this->Refuse("a boolean register above b15");
    }

    // Nobody sets the boolean registers.
    return this->m_w.ConstBool(false);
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
