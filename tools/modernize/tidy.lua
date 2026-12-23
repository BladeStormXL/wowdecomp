-- tidy.lua list <tool folder> <root> <file list> <work folder> <build folder>...: writes <work folder>/units, the
--   translation units of the tree in each build folder, as "fixes file", "build folder", "source" separated by NUL.
-- tidy.lua apply <tool folder> <root> <file list> <work folder>: applies the fixes that clang-tidy exported there.
--   Every fix is taken once, whatever the number of units that report it and their order. Of two fixes that touch the
--   same text, the first in the order of position and content is taken and the other is left for the next round.
--   Writes <work folder>/result: the number of fixes applied and the number left.
local mode, toolDir, root, listPath, workDir = arg[1], arg[2], arg[3], arg[4], arg[5]
package.path = toolDir .. "/?.lua;" .. package.path
local lib = require("lib")

local public = lib.matcher(lib.readList(toolDir .. "/public-headers.txt"))
local scope = {}
for _, path in ipairs(lib.files(listPath, toolDir, lib.sources)) do
    if not public(path) then scope[path:lower()] = path end
end

-- A path of clang or CMake as a path of the tree, or nil when it is outside or not ours to change.
local prefix = root:gsub("\\", "/"):lower() .. "/"
local function relative(path)
    path = path:gsub("\\\\", "/"):gsub("\\", "/")
    if path:sub(1, #prefix):lower() ~= prefix then return nil end
    return scope[path:sub(#prefix + 1):lower()]
end

if mode == "list" then
    local units, count = {}, 0
    for index = 6, #arg do
        local build = arg[index]
        local text = assert(lib.read(build .. "/compile_commands.json"),
            build .. " has no compile_commands.json: configure it with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON")
        local sources = {}
        for file in text:gmatch('"file": "([^"]+)"') do
            local path = relative(file)
            -- A file that a step removed is still in the list of tracked files.
            if path and path:find("%.cpp$") and lib.read(root .. "/" .. path) then sources[#sources + 1] = path end
        end
        table.sort(sources)
        for _, path in ipairs(sources) do
            count = count + 1
            units[#units + 1] = string.format("%s/fixes-%05d.yaml%s%s%s%s/%s%s", workDir, count, "\0", build, "\0", root, path, "\0")
        end
    end
    lib.write(workDir .. "/units", table.concat(units))
    print(string.format("tidy: %d translation units", count))
    return
end

-- A YAML scalar as clang writes it: plain, 'single quoted' or "double quoted", on one line.
local escapes = { n = "\n", t = "\t", r = "\r", ["\\"] = "\\", ['"'] = '"', ["0"] = "\0" }
local function scalar(text)
    text = text:gsub("^%s+", ""):gsub("%s+$", "")
    local single = text:match("^'(.*)'$")
    if single then return (single:gsub("''", "'")) end
    local double = text:match('^"(.*)"$')
    if double then
        return (double:gsub("\\(.)", function(char)
            return assert(escapes[char], "unknown escape in a fix: \\" .. char)
        end))
    end
    assert(not text:find("^['\"]"), "a fix runs over several lines: " .. text)
    return text
end

-- The fixes that tidy-skip.txt leaves out.
local skips = {}
for _, entry in ipairs(lib.readList(toolDir .. "/tidy-skip.txt")) do
    local check, words = entry:match("^([%w%-]+):%s*(.+)$")
    assert(check, "tidy-skip.txt: " .. entry)
    skips[#skips + 1] = { check = check, words = words }
end
local function skipped(fix)
    for _, skip in ipairs(skips) do
        if fix.check == skip.check and (fix.message or ""):find(skip.words, 1, true) then return true end
    end
    return false
end
local skippedCount = 0

-- The fixes, one entry for each different one.
local fixes, seen = {}, {}
local unitCount = 0
local units = assert(lib.read(workDir .. "/units"), "no list of units")
for fixesPath in units:gmatch("([^%z]+)%z[^%z]+%z[^%z]+%z") do
    unitCount = unitCount + 1
    local text = lib.read(fixesPath)
    if text then
        local fix, replacement
        local function close()
            if fix and #fix.replacements > 0 and not fix.outside then
                table.sort(fix.replacements, function(a, b)
                    if a.path ~= b.path then return a.path < b.path end
                    if a.offset ~= b.offset then return a.offset < b.offset end
                    if a.length ~= b.length then return a.length < b.length end
                    return a.text < b.text
                end)
                local parts = {}
                for index, item in ipairs(fix.replacements) do
                    parts[index] = string.format("%s\1%010d\1%010d\1%s", item.path, item.offset, item.length, item.text)
                end
                fix.key = table.concat(parts, "\2")
                if not seen[fix.key] then
                    seen[fix.key] = true
                    if skipped(fix) then
                        skippedCount = skippedCount + 1
                    else
                        fixes[#fixes + 1] = fix
                    end
                end
            end
            fix = nil
        end
        for line in text:gmatch("[^\r\n]+") do
            local name = line:match("^  %- DiagnosticName:%s*(.-)%s*$")
            if name then
                close()
                fix = { check = scalar(name), replacements = {} }
            elseif fix then
                local message = line:match("^      Message:%s*(.-)%s*$")
                if message and not fix.message then fix.message = scalar(message) end
                local path = line:match("^%s+%- FilePath:%s*(.-)%s*$")
                if path then
                    replacement = { path = relative(scalar(path)) }
                    if replacement.path then
                        fix.replacements[#fix.replacements + 1] = replacement
                    else
                        fix.outside = true
                    end
                elseif replacement then
                    local key, value = line:match("^%s+(%a+):%s?(.*)$")
                    if key == "Offset" then
                        replacement.offset = tonumber(value)
                    elseif key == "Length" then
                        replacement.length = tonumber(value)
                    elseif key == "ReplacementText" then
                        replacement.text = scalar(value)
                        replacement = nil
                    end
                end
            end
        end
        close()
    end
end
table.sort(fixes, function(a, b) return a.key < b.key end)

-- Take the fixes that do not touch text another taken fix changes.
local taken = {}
local function clash(item)
    for _, other in ipairs(taken[item.path] or {}) do
        local same = other.offset == item.offset and other.length == item.length and other.text == item.text
        if not same then
            local itemEnd, otherEnd = item.offset + item.length, other.offset + other.length
            if item.offset < otherEnd and other.offset < itemEnd then return true end
            if item.length == 0 and other.length == 0 and item.offset == other.offset then return true end
            if item.length == 0 and item.offset > other.offset and item.offset < otherEnd then return true end
            if other.length == 0 and other.offset > item.offset and other.offset < itemEnd then return true end
        end
    end
    return false
end
local applied, left, byCheck = 0, 0, {}
for _, fix in ipairs(fixes) do
    local free = true
    for _, item in ipairs(fix.replacements) do
        if clash(item) then free = false break end
    end
    if free then
        for _, item in ipairs(fix.replacements) do
            taken[item.path] = taken[item.path] or {}
            table.insert(taken[item.path], item)
        end
        applied = applied + 1
        byCheck[fix.check] = (byCheck[fix.check] or 0) + 1
    else
        left = left + 1
    end
end

local paths = {}
for path in pairs(taken) do paths[#paths + 1] = path end
table.sort(paths)
for _, path in ipairs(paths) do
    local items = taken[path]
    table.sort(items, function(a, b)
        if a.offset ~= b.offset then return a.offset > b.offset end
        return a.length > b.length
    end)
    local full = root .. "/" .. path
    local text = assert(lib.read(full), "cannot read " .. path)
    local previous
    for _, item in ipairs(items) do
        local same = previous and previous.offset == item.offset and previous.length == item.length
            and previous.text == item.text
        if not same then
            assert(item.offset + item.length <= #text, "a fix beyond the end of " .. path)
            text = text:sub(1, item.offset) .. item.text .. text:sub(item.offset + item.length + 1)
        end
        previous = item
    end
    lib.write(full, text)
end

local checks = {}
for check in pairs(byCheck) do checks[#checks + 1] = check end
table.sort(checks)
for _, check in ipairs(checks) do print(string.format("tidy: %6d %s", byCheck[check], check)) end
print(string.format("tidy: %d units read, %d fixes applied in %d files, %d left for another round, %d left out by tidy-skip.txt",
    unitCount, applied, #paths, left, skippedCount))
lib.write(workDir .. "/result", applied .. " " .. left .. "\n")
