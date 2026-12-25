# dxil-spirv: Direct3D 12 programs (DXIL) to SPIR-V. See README.md for the version and for what was left out.
add_library(dxil-spirv STATIC
    dxil_spirv_c.cpp
    dxil_converter.cpp
    dxil_parser.cpp
    llvm_bitcode_parser.cpp
    memory_stream.cpp
    cfg_structurizer.cpp
    cfg_structurizer_debug.cpp
    cfg_structurizer_operations.cpp
    cfg_structurizer_passes.cpp
    cfg_structurizer_traversal.cpp
    node.cpp
    node_pool.cpp
    descriptor_qa.cpp
    spirv_module.cpp
    spirv_module_instrumentation.cpp
    opcodes/opcodes_dxil_builtins.cpp
    opcodes/opcodes_llvm_builtins.cpp
    opcodes/dxil/dxil_ags.cpp
    opcodes/dxil/dxil_arithmetic.cpp
    opcodes/dxil/dxil_buffer.cpp
    opcodes/dxil/dxil_common.cpp
    opcodes/dxil/dxil_compute.cpp
    opcodes/dxil/dxil_geometry.cpp
    opcodes/dxil/dxil_mesh.cpp
    opcodes/dxil/dxil_nvapi.cpp
    opcodes/dxil/dxil_pixel_ops.cpp
    opcodes/dxil/dxil_ray_tracing.cpp
    opcodes/dxil/dxil_resources.cpp
    opcodes/dxil/dxil_sampling.cpp
    opcodes/dxil/dxil_tessellation.cpp
    opcodes/dxil/dxil_waveops.cpp
    opcodes/dxil/dxil_workgraph.cpp
    bc/context.cpp
    bc/disassembler.cpp
    bc/function.cpp
    bc/instruction.cpp
    bc/metadata.cpp
    bc/module.cpp
    bc/type.cpp
    bc/value.cpp
    debug/logging.cpp
    util/thread_local_allocator.cpp
    third_party/bc-decoder/llvm_decoder.cpp
    third_party/glslang-spirv/SpvBuilder.cpp
    without-direct3d-11/module_dxbc_ir.cpp
)

# Only the C interface is for the caller.
target_include_directories(dxil-spirv
    SYSTEM PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/bc
        ${CMAKE_CURRENT_SOURCE_DIR}/debug
        ${CMAKE_CURRENT_SOURCE_DIR}/util
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/bc-decoder
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glslang-spirv
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/spirv-headers/include/spirv/unified1
)

target_compile_definitions(dxil-spirv
    PRIVATE
        HAVE_LLVMBC
        AMD_EXTENSIONS
)

# Its warnings are its own. It is written without run time type information, and without exceptions too, but it is
# compiled with them: its code writes through a null pointer when its allocator gives one, so the functions the caller
# gives for its memory throw instead, and the exception must cross this code with its objects destroyed on the way. A
# function and a datum each get their section, so that a link can leave out what nothing calls.
target_compile_options(dxil-spirv PRIVATE -w -fno-rtti -ffunction-sections -fdata-sections)

# A link that is optimized across files drops what is not called by itself; any other is told to. The caller sets
# DXIL_SPIRV_THIN_LTO_IN_RELEASE when its Release build is linked so; without it every link is told.
if (DXIL_SPIRV_THIN_LTO_IN_RELEASE)
    target_link_options(dxil-spirv INTERFACE $<$<NOT:$<CONFIG:Release>>:-Wl,--gc-sections>)
else ()
    target_link_options(dxil-spirv INTERFACE -Wl,--gc-sections)
endif ()
