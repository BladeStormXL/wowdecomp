#include <bit>
#include <windows.h>
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

namespace {

/// spv_diagnostic_t.
struct Diagnostic {
    size_t line;
    size_t column;
    size_t index;
    char* error;
    bool isTextSource;
};

/// spv_const_binary_t.
struct Binary {
    const uint32_t* words;
    size_t count;
};

/// SPV_ENV_VULKAN_1_3.
constexpr int VULKAN_1_3 = 25;

template <typename Function>
void Find(HMODULE module, const char* name, Function& function) {
    function = std::bit_cast<Function>(GetProcAddress(module, name));
}

} // namespace

struct Validator::Functions {
    void* (*createContext)(int) = nullptr;
    void (*destroyContext)(void*) = nullptr;
    void* (*createOptions)() = nullptr;
    void (*destroyOptions)(void*) = nullptr;
    void (*setScalarBlockLayout)(void*, bool) = nullptr;
    int (*validate)(void*, void*, const Binary*, Diagnostic**) = nullptr;
    void (*destroyDiagnostic)(Diagnostic*) = nullptr;
};

Validator::Validator(const std::string& dll) : m_functions(std::make_unique<Functions>()) {
    const HMODULE module = LoadLibraryA(dll.c_str());

    if (!module) {
        return;
    }

    Functions& f = *this->m_functions;
    Find(module, "spvContextCreate", f.createContext);
    Find(module, "spvContextDestroy", f.destroyContext);
    Find(module, "spvValidatorOptionsCreate", f.createOptions);
    Find(module, "spvValidatorOptionsDestroy", f.destroyOptions);
    Find(module, "spvValidatorOptionsSetScalarBlockLayout", f.setScalarBlockLayout);
    Find(module, "spvValidateWithOptions", f.validate);
    Find(module, "spvDiagnosticDestroy", f.destroyDiagnostic);

    if (f.createContext && f.destroyContext && f.createOptions && f.destroyOptions && f.setScalarBlockLayout && f.validate && f.destroyDiagnostic) {
        this->m_context = f.createContext(VULKAN_1_3);
        this->m_options = f.createOptions();
        f.setScalarBlockLayout(this->m_options, true);
    }
}

Validator::~Validator() {
    if (this->m_context) {
        this->m_functions->destroyOptions(this->m_options);
        this->m_functions->destroyContext(this->m_context);
    }
}

bool Validator::Validate(std::span<const uint32_t> module, std::string& message) const {
    const Binary binary = { module.data(), module.size() };
    Diagnostic* diagnostic = nullptr;
    const bool valid = this->m_functions->validate(this->m_context, this->m_options, &binary, &diagnostic) == 0;
    message = diagnostic && diagnostic->error ? diagnostic->error : "";
    this->m_functions->destroyDiagnostic(diagnostic);
    return valid;
}

} // namespace ModernProgramsTest
