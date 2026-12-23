-- pragma-once.lua <tool folder> <root> <file list>: replaces the include guard of a header by "#pragma once".
-- A header is changed when its first code is "#ifndef X" then "#define X", the "#endif" of that pair is its last
-- code, X appears nowhere else on a preprocessor line of the tree and no other header uses X as its guard.
local toolDir, root, listPath = arg[1], arg[2], arg[3]
package.path = toolDir .. "/?.lua;" .. package.path
local lib = require("lib")

local public = lib.matcher(lib.readList(toolDir .. "/public-headers.txt"))

-- The guard of a header: { name, first, second, last } with the numbers of its three lines, or nil.
local function guard(text, lines)
    local offsets = lib.offsets(lines)
    local _, inside = lib.scan(text)
    -- The lines that hold code: not blank, not made of comments only.
    local code = {}
    for index, line in ipairs(lines) do
        if not inside(offsets[index]) then
            local stripped = line.text:gsub("/%*.-%*/", ""):gsub("//.*$", "")
            if stripped:find("%S") and not stripped:find("^%s*/%*") then code[#code + 1] = index end
        end
    end
    if #code < 3 then return nil end
    local first, second, last = code[1], code[2], code[#code]
    local name = lines[first].text:gsub("^\239\187\191", ""):match("^%s*#%s*ifndef%s+([%a_][%w_]*)%s*$")
        or lines[first].text:gsub("^\239\187\191", ""):match("^%s*#%s*if%s+!%s*defined%s*%(%s*([%a_][%w_]*)%s*%)%s*$")
    if not name then return nil end
    if lines[second].text:match("^%s*#%s*define%s+([%a_][%w_]*)%s*$") ~= name then return nil end
    if lib.directive(lines[last].text) ~= "endif" then return nil end
    -- The last #endif must close the first #ifndef.
    local depth = 0
    for position, index in ipairs(code) do
        local directive = lib.directive(lines[index].text)
        if directive == "if" or directive == "ifdef" or directive == "ifndef" then
            depth = depth + 1
        elseif directive == "endif" then
            depth = depth - 1
            if depth == 0 and position ~= #code then return nil end
        elseif directive == "pragma" and lines[index].text:find("^%s*#%s*pragma%s+once") then
            return nil
        end
    end
    if depth ~= 0 then return nil end
    return { name = name, first = first, second = second, last = last }
end

-- First the candidates, then every use of their names on preprocessor lines of the tree.
local candidates, owners = {}, {}
local files = lib.files(listPath, toolDir, lib.sources)
local texts = {}
for _, path in ipairs(files) do
    local text = lib.read(root .. "/" .. path)
    texts[path] = text
    local extension = path:match("%.([%w_]+)$")
    if text and lib.headers[extension] and not public(path) and text:find("#%s*if") then
        local lines = lib.lines(text)
        local found = guard(text, lines)
        if found then
            found.lines = lines
            candidates[path] = found
            owners[found.name] = (owners[found.name] or 0) + 1
        end
    end
end

local uses = {}
for _, path in ipairs(files) do
    local text = texts[path]
    if text then
        for line in text:gmatch("[^\r\n]+") do
            if line:find("^%s*#") then
                for name in line:gsub("//.*$", ""):gmatch("[%a_][%w_]*") do
                    if owners[name] then uses[name] = (uses[name] or 0) + 1 end
                end
            end
        end
    end
end

local changed, shared, used, unknown = 0, 0, 0, 0
for _, path in ipairs(files) do
    local found = candidates[path]
    local extension = path:match("%.([%w_]+)$")
    if not found and texts[path] and lib.headers[extension] and not public(path)
        and not texts[path]:find("#%s*pragma%s+once") then
        print("pragma-once: " .. path .. " has no guard that the step recognises and no #pragma once")
        unknown = unknown + 1
    end
    if found then
        if owners[found.name] > 1 then
            print("pragma-once: " .. path .. " keeps its guard: " .. found.name .. " guards more than one header")
            shared = shared + 1
        elseif uses[found.name] ~= 2 then
            print("pragma-once: " .. path .. " keeps its guard: " .. found.name .. " is used elsewhere")
            used = used + 1
        else
            local lines = found.lines
            local start = lines[found.first].text:match("^(\239\187\191)") or ""
            lines[found.first].text = start .. "#pragma once"
            lines[found.second].drop = true
            lines[found.last].drop = true
            if lib.update(root .. "/" .. path, texts[path], lib.join(lines)) then changed = changed + 1 end
        end
    end
end
print(string.format("pragma-once: %d headers changed, %d kept for a shared guard, %d kept for a guard used elsewhere, %d not recognised",
    changed, shared, used, unknown))
