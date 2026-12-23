-- format-list.lua <tool folder> <root> <file list> <output>: the files that clang-format may change, separated by
-- NUL: the C++ files of the tree without the public C headers.
local toolDir, root, listPath, output = arg[1], arg[2], arg[3], arg[4]
package.path = toolDir .. "/?.lua;" .. package.path
local lib = require("lib")

local public = lib.matcher(lib.readList(toolDir .. "/public-headers.txt"))
local parts = {}
for _, path in ipairs(lib.files(listPath, toolDir, lib.sources)) do
    -- A file that a step removed is still in the list of tracked files.
    if not public(path) and lib.read(root .. "/" .. path) then parts[#parts + 1] = root .. "/" .. path .. "\0" end
end
lib.write(output, table.concat(parts))
