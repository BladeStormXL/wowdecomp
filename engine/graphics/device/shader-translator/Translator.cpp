#include "Engine/Source/Gx/Vulkan/Translator/Translator.h"
#include "Engine/Source/Gx/Vulkan/Translator/Emitter.h"

namespace GxVk {

bool Translate(const uint8_t* code, size_t size, const TranslateOptions& options, Translation& translation, std::string* error) {
    ShaderModel::Bytecode program;

    if (!ShaderModel::DecodeBytecode(code, size, program, error)) {
        translation = Translation();
        return false;
    }

    return ShaderModel::Emitter(program, translation, options).Run(error);
}

} // namespace GxVk
