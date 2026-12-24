// Not a file of dxil-spirv: it stands for its bc/module_dxbc_ir.cpp, which reads Direct3D 11 bytecode through the
// dxbc-spirv project. The client only gives Direct3D 12 bitcode, so both are left out, and the two functions the rest of
// the library still names find nothing to read.

#include "module.hpp"

namespace LLVMBC {

Module *parseDXBCIR(LLVMContext &, dxbc_spv::ir::Builder &)
{
	return nullptr;
}

Module *parseDXBCBinary(LLVMContext &, const void *, size_t)
{
	return nullptr;
}

} // namespace LLVMBC
