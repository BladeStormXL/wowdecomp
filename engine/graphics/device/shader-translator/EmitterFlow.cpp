#include "engine/graphics/device/shader-translator/Emitter.h"

namespace GxVk::ShaderModel {

using enum spv::Op;

namespace {
    // The only source modifier a b# can have: if !b0.
    constexpr uint8_t MODIFIER_NOT = 13;
}

Emitter::Id Emitter::Compare(uint8_t control, Id a, Id b) {
    spv::Op op;

    switch (control) {
        case 1: op = OpFOrdGreaterThan; break;
        case 2: op = OpFOrdEqual; break;
        case 3: op = OpFOrdGreaterThanEqual; break;
        case 4: op = OpFOrdLessThan; break;
        case 5: op = OpFUnordNotEqual; break;
        case 6: op = OpFOrdLessThanEqual; break;
        default:
            this->Refuse("comparison " + std::to_string(control));
            return this->m_w.ConstBool(false);
    }

    return this->m_w.Op(op, this->m_bool, { a, b });
}

void Emitter::OpenIf(Id condition) {
    Construct construct;
    construct.merge = this->m_w.NewId();
    construct.otherwise = this->m_w.NewId();
    const Id then = this->m_w.NewId();
    this->m_w.OpVoid(OpSelectionMerge, { construct.merge, static_cast<uint32_t>(spv::SelectionControlMask::MaskNone) });
    this->m_w.OpVoid(OpBranchConditional, { condition, then, construct.otherwise });
    this->m_w.Label(then);
    this->m_constructs.push_back(construct);
}

void Emitter::Break(Id condition) {
    const Construct* loop = nullptr;

    for (auto it = this->m_constructs.rbegin(); it != this->m_constructs.rend(); ++it) {
        if (it->loop) {
            loop = &*it;
            break;
        }
    }

    if (!loop) {
        this->Refuse("a break outside a loop");
        return;
    }

    const Id next = this->m_w.NewId();

    if (condition) {
        this->m_w.OpVoid(OpSelectionMerge, { next, static_cast<uint32_t>(spv::SelectionControlMask::MaskNone) });
        this->m_w.OpVoid(OpBranchConditional, { condition, loop->merge, next });
    } else {
        this->m_w.OpVoid(OpBranch, { loop->merge });
    }

    this->m_w.Label(next);
}

bool Emitter::EmitFlow(const Instruction& instruction, bool& handled) {
    handled = true;
    const Source* s = instruction.sources;

    switch (instruction.opcode) {
        case OPCODE_IF: {
            if (instruction.sourceCount != 1 || s[0].reg.type != RegisterType::ConstBool) {
                return this->Refuse("an if on something other than b#");
            }

            if (s[0].modifier != 0 && s[0].modifier != MODIFIER_NOT) {
                return this->Refuse("source modifier " + std::to_string(s[0].modifier) + " on b#");
            }

            const Id value = this->BoolRegister(s[0].reg.number);
            this->OpenIf(s[0].modifier == MODIFIER_NOT ? this->m_w.Op(OpLogicalNot, this->m_bool, { value }) : value);
            return this->m_error.empty();
        }

        case OPCODE_IFC:
            this->OpenIf(this->Compare(instruction.control, this->ReadScalar(s[0]), this->ReadScalar(s[1])));
            return this->m_error.empty();

        case OPCODE_ELSE: {
            if (this->m_constructs.empty() || this->m_constructs.back().loop || this->m_constructs.back().hasElse) {
                return this->Refuse("an else without its if");
            }

            Construct& construct = this->m_constructs.back();
            this->m_w.OpVoid(OpBranch, { construct.merge });
            this->m_w.Label(construct.otherwise);
            construct.hasElse = true;
            return true;
        }

        case OPCODE_ENDIF: {
            if (this->m_constructs.empty() || this->m_constructs.back().loop) {
                return this->Refuse("an endif without its if");
            }

            const Construct construct = this->m_constructs.back();
            this->m_constructs.pop_back();
            this->m_w.OpVoid(OpBranch, { construct.merge });

            if (!construct.hasElse) {
                this->m_w.Label(construct.otherwise);
                this->m_w.OpVoid(OpBranch, { construct.merge });
            }

            this->m_w.Label(construct.merge);
            return true;
        }

        case OPCODE_LOOP:
        case OPCODE_REP: {
            // loop aL, i#: i#.x iterations, aL from i#.y by i#.z. rep i#: i#.x iterations.
            const Source& counter = instruction.opcode == OPCODE_LOOP ? s[1] : s[0];
            const uint32_t needed = instruction.opcode == OPCODE_LOOP ? 2u : 1u;

            if (instruction.sourceCount != needed || counter.reg.type != RegisterType::ConstInt) {
                return this->Refuse("a loop that does not count with i#");
            }

            const Id integers = this->IntRegister(counter.reg.number);
            Construct construct;
            construct.loop = true;
            construct.count = this->m_w.Op(OpCompositeExtract, this->m_int, { integers, 0 });
            construct.counter = this->m_w.LocalVariable(this->m_ptrFunctionInt);
            this->m_w.OpVoid(OpStore, { construct.counter, this->m_w.ConstInt(0) });

            if (instruction.opcode == OPCODE_LOOP) {
                construct.step = this->m_w.Op(OpCompositeExtract, this->m_int, { integers, 2 });
                construct.loopRegister = this->m_w.LocalVariable(this->m_ptrFunctionInt);
                this->m_w.OpVoid(OpStore, { construct.loopRegister, this->m_w.Op(OpCompositeExtract, this->m_int, { integers, 1 }) });
            }

            construct.header = this->m_w.NewId();
            construct.merge = this->m_w.NewId();
            construct.continueBlock = this->m_w.NewId();
            const Id body = this->m_w.NewId();
            this->m_w.OpVoid(OpBranch, { construct.header });
            this->m_w.Label(construct.header);
            const Id done = this->m_w.Op(OpLoad, this->m_int, { construct.counter });
            const Id more = this->m_w.Op(OpSLessThan, this->m_bool, { done, construct.count });
            this->m_w.OpVoid(OpLoopMerge, { construct.merge, construct.continueBlock, static_cast<uint32_t>(spv::LoopControlMask::MaskNone) });
            this->m_w.OpVoid(OpBranchConditional, { more, body, construct.merge });
            this->m_w.Label(body);
            this->m_constructs.push_back(construct);
            return this->m_error.empty();
        }

        case OPCODE_ENDLOOP:
        case OPCODE_ENDREP: {
            if (this->m_constructs.empty() || !this->m_constructs.back().loop || (this->m_constructs.back().loopRegister != 0) != (instruction.opcode == OPCODE_ENDLOOP)) {
                return this->Refuse("an endloop or endrep without its loop");
            }

            const Construct construct = this->m_constructs.back();
            this->m_constructs.pop_back();
            this->m_w.OpVoid(OpBranch, { construct.continueBlock });
            this->m_w.Label(construct.continueBlock);
            const Id done = this->m_w.Op(OpLoad, this->m_int, { construct.counter });
            this->m_w.OpVoid(OpStore, { construct.counter, this->m_w.Op(OpIAdd, this->m_int, { done, this->m_w.ConstInt(1) }) });

            if (construct.loopRegister) {
                const Id value = this->m_w.Op(OpLoad, this->m_int, { construct.loopRegister });
                this->m_w.OpVoid(OpStore, { construct.loopRegister, this->m_w.Op(OpIAdd, this->m_int, { value, construct.step }) });
            }

            this->m_w.OpVoid(OpBranch, { construct.header });
            this->m_w.Label(construct.merge);
            return true;
        }

        case OPCODE_BREAK:
            this->Break(0);
            return this->m_error.empty();

        case OPCODE_BREAKC:
            this->Break(this->Compare(instruction.control, this->ReadScalar(s[0]), this->ReadScalar(s[1])));
            return this->m_error.empty();

        default:
            handled = false;
            return false;
    }
}

} // namespace GxVk::ShaderModel
