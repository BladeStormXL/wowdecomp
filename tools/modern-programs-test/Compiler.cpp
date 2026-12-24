#include <atomic>
#include <fstream>
#include <windows.h>
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

namespace {

/// The longest a program of a few lines may take to compile.
constexpr DWORD COMPILE_MILLISECONDS = 60000;

std::atomic<uint32_t> g_compiled{ 0 };

} // namespace

bool Compiler::Compile(const char* source, const char* profile, Bytes& program, std::string& message) const {
    namespace fs = std::filesystem;

    program.clear();

    std::error_code error;
    const std::string name = "modern-programs-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(g_compiled++);
    const fs::path in = fs::temp_directory_path(error) / (name + ".hlsl");
    const fs::path out = fs::temp_directory_path(error) / (name + ".bin");

    {
        std::ofstream file(in, std::ios::binary);
        file << source;
    }

    std::string command = "\"" + this->m_executable + "\" -nologo -T " + profile + " -E main -Fo \"" + out.string() + "\" \"" + in.string() + "\"";
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    DWORD exitCode = 1;

    if (!CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process)) {
        message = "the compiler cannot be started: " + this->m_executable;
    } else {
        if (WaitForSingleObject(process.hProcess, COMPILE_MILLISECONDS) != WAIT_OBJECT_0) {
            TerminateProcess(process.hProcess, 1);
            message = "the compiler did not end";
        } else if (!GetExitCodeProcess(process.hProcess, &exitCode) || exitCode != 0) {
            message = "the compiler refused the program";
        } else {
            program = ReadFile(out);
            // The compiler may leave the digest to a signing step it does not have.
            SignProgram(program);
        }

        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }

    fs::remove(in, error);
    fs::remove(out, error);
    return !program.empty();
}

} // namespace ModernProgramsTest
