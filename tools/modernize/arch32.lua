-- arch32.lua <tool folder> <root> <file list>: removes what is compiled for 32-bit Windows only. The files of "win32"
-- folders, the preprocessor branches that arch-macros.txt decides, and the CMake lines for both.
local toolDir, root, listPath = arg[1], arg[2], arg[3]
package.path = toolDir .. "/?.lua;" .. package.path
local lib = require("lib")

local known = {}
for _, entry in ipairs(lib.readList(toolDir .. "/arch-macros.txt")) do
    local name, state = entry:match("^(%S+)%s+(%S+)$")
    assert(state == "defined" or state == "undefined", "arch-macros.txt: " .. entry)
    known[name] = state == "defined"
end

local function in32(path)
    return ("/" .. path):find("/win32/", 1, true) ~= nil
end

-- A condition with three answers: true, false, or nil when it depends on something else. Understands defined(X),
-- defined X, a bare X, !, &&, || and parentheses.
local function evaluate(expression)
    local tokens = {}
    local rest = expression:gsub("//.*$", ""):gsub("/%*.-%*/", " ")
    local position = 1
    while position <= #rest do
        local space = rest:match("^%s+", position)
        if space then
            position = position + #space
        else
            local token = rest:match("^[%a_][%w_]*", position) or rest:match("^&&", position) or rest:match("^||", position)
                or rest:match("^[!()]", position)
            if not token or rest:match("^!=", position) then return nil end
            tokens[#tokens + 1] = token
            position = position + #token
        end
    end
    local at = 1
    local failed = false
    local parseOr
    local function parsePrimary()
        local token = tokens[at]
        at = at + 1
        if token == "!" then
            local value = parsePrimary()
            if value == nil then return nil end
            return not value
        elseif token == "(" then
            local value = parseOr()
            if tokens[at] ~= ")" then failed = true end
            at = at + 1
            return value
        elseif token == "defined" then
            local name
            if tokens[at] == "(" then
                name = tokens[at + 1]
                if tokens[at + 2] ~= ")" then failed = true end
                at = at + 3
            else
                name = tokens[at]
                at = at + 1
            end
            if not name or not name:find("^[%a_]") then failed = true return nil end
            return known[name]
        elseif token and token:find("^[%a_]") then
            return known[token]
        end
        failed = true
        return nil
    end
    local function parseAnd()
        local value = parsePrimary()
        while tokens[at] == "&&" do
            at = at + 1
            local right = parsePrimary()
            if value == false or right == false then
                value = false
            elseif value == nil or right == nil then
                value = nil
            else
                value = true
            end
        end
        return value
    end
    parseOr = function()
        local value = parseAnd()
        while tokens[at] == "||" do
            at = at + 1
            local right = parseAnd()
            if value == true or right == true then
                value = true
            elseif value == nil or right == nil then
                value = nil
            else
                value = false
            end
        end
        return value
    end
    local value = parseOr()
    if failed or at <= #tokens then return nil end
    return value
end

-- Walks a chain of conditions. open(line) gives the kind of a line ("if", "elif", "else", "endif" or nil) and the
-- value of its condition; rewrite(line, kind) changes the word of a line that stays. Returns the number of lines
-- dropped. Lines kept under a condition that went are passed to kept(line, depth).
local function resolve(lines, classify, rewrite, kept)
    local stack, dropped = {}, 0
    local function live()
        local frame = stack[#stack]
        return not frame or frame.live
    end
    for _, line in ipairs(lines) do
        local kind, value = classify(line)
        local drop = false
        if kind == "if" then
            local frame = { dead = not live() }
            if frame.dead then
                frame.live = false
                drop = true
            elseif value == true then
                frame.decided, frame.live, frame.open = true, true, false
                drop = true
            elseif value == false then
                frame.live, frame.open = false, false
                drop = true
            else
                frame.live, frame.open = true, true
            end
            stack[#stack + 1] = frame
        elseif kind == "elif" or kind == "else" then
            local frame = assert(stack[#stack], "a branch without its condition")
            if kind == "else" and not frame.dead and not frame.decided then value = true end
            if frame.dead or frame.decided or value == false then
                frame.live = false
                drop = true
            elseif value == true then
                frame.decided, frame.live = true, true
                if frame.open then
                    if kind == "elif" then rewrite(line, "else") end
                else
                    drop = true
                end
            else
                frame.live = true
                if not frame.open then
                    rewrite(line, "if")
                    frame.open = true
                end
            end
        elseif kind == "endif" then
            local frame = assert(stack[#stack], "an end without its condition")
            drop = not frame.open
            stack[#stack] = nil
        else
            drop = not live()
            if not drop and kept then
                local depth = 0
                for _, frame in ipairs(stack) do
                    if not frame.open then depth = depth + 1 end
                end
                if depth > 0 then kept(line, depth) end
            end
        end
        if drop then
            line.drop = true
            dropped = dropped + 1
        end
    end
    assert(#stack == 0, "a condition without its end")
    return dropped
end

local removed, changed, branchLines = 0, 0, 0
local remaining = {}

-- C++: the files of win32 folders go, then the branches.
for _, path in ipairs(lib.files(listPath, toolDir, lib.sources)) do
    local full = root .. "/" .. path
    if in32(path) then
        if lib.read(full) then
            assert(os.remove(full), "cannot remove " .. path)
            removed = removed + 1
        end
    else
        remaining[#remaining + 1] = path
    end
end

for _, path in ipairs(remaining) do
    local full = root .. "/" .. path
    local text = lib.read(full)
    if text and (text:find("#%s*if") or text:find("#%s*elif")) then
        local lines = lib.lines(text)
        local offsets = lib.offsets(lines)
        local _, inside = lib.scan(text)
        local continued = false
        local function classify(line)
            local index = line.index
            local wasContinued = continued
            continued = line.text:sub(-1) == "\\"
            if wasContinued or inside(offsets[index]) then return nil end
            local name, rest = lib.directive(line.text)
            if name == "if" then
                if continued then return "if", nil end
                return "if", evaluate(rest)
            elseif name == "ifdef" or name == "ifndef" then
                local macro = rest:match("^%s+([%a_][%w_]*)")
                local value = macro and known[macro]
                if value ~= nil and name == "ifndef" then value = not value end
                return "if", value
            elseif name == "elif" then
                if continued then return "elif", nil end
                return "elif", evaluate(rest)
            elseif name == "elifdef" or name == "elifndef" then
                return "elif", nil
            elseif name == "else" or name == "endif" then
                return name
            end
            return nil
        end
        local function rewrite(line, kind)
            line.text = line.text:gsub("^(%s*#%s*)elif.*$", function(start)
                return kind == "else" and (start .. "else") or (start .. "if" .. line.text:match("^%s*#%s*elif(.*)$"))
            end)
        end
        for index, line in ipairs(lines) do line.index = index end
        local ok, result = pcall(resolve, lines, classify, rewrite)
        if not ok then
            print("win32: " .. path .. " left as it is: " .. tostring(result))
        else
            branchLines = branchLines + result
            if lib.update(full, text, lib.join(lines)) then changed = changed + 1 end
        end
    end
end

-- CMake: the lines that name a file or a pattern in a win32 folder go, then the branches.
local cmakeKnown = {
    ["WOWDECOMP_ARCH_64"] = true,
    ["WOWDECOMP_ARCH_32"] = false,
    ["CMAKE_SIZEOF_VOID_P EQUAL 8"] = true,
    ["CMAKE_SIZEOF_VOID_P EQUAL 4"] = false,
}
local cmakeChanged, cmakeLines = 0, 0
for _, path in ipairs(lib.files(listPath, toolDir, lib.cmake)) do
    local full = root .. "/" .. path
    local text = lib.read(full)
    if text then
        local lines = lib.lines(text)
        for _, line in ipairs(lines) do
            local item = line.text:match('^%s*"?([^%s"()#]+)"?%s*$')
            if item and in32(item) then
                line.drop = true
                cmakeLines = cmakeLines + 1
            end
        end
        local function classify(line)
            if line.drop then return nil end
            local word, condition = line.text:match("^%s*(%a+)%s*%((.*)%)%s*$")
            if not word then return nil end
            word = word:lower()
            if word == "if" or word == "elseif" then
                condition = condition:gsub("^%s+", ""):gsub("%s+$", "")
                local value = cmakeKnown[condition]
                local negated = condition:match("^NOT%s+(.*)$")
                if negated and cmakeKnown[negated] ~= nil then value = not cmakeKnown[negated] end
                return word == "if" and "if" or "elif", value
            elseif word == "else" or word == "endif" then
                return word
            end
            return nil
        end
        local function rewrite(line, kind)
            if kind == "else" then
                line.text = line.text:gsub("^(%s*)%a+%s*%(.*$", "%1else ()")
            else
                line.text = line.text:gsub("^(%s*)%a+", "%1if")
            end
        end
        -- The lines of a branch that stays without its condition move one step to the left for each such condition.
        local function kept(line, depth)
            for _ = 1, depth do
                line.text = line.text:gsub("^    ", "", 1)
            end
        end
        local ok, result = pcall(resolve, lines, classify, rewrite, kept)
        if not ok then
            print("win32: " .. path .. " left as it is: " .. tostring(result))
        else
            cmakeLines = cmakeLines + result
            if lib.update(full, text, lib.join(lines)) then cmakeChanged = cmakeChanged + 1 end
        end
    end
end

-- What still names a file that went.
local dangling = 0
for _, path in ipairs(remaining) do
    local text = lib.read(root .. "/" .. path)
    for include in (text or ""):gmatch('#%s*include%s*["<]([^">]+)[">]') do
        if in32(include) then
            print("win32: " .. path .. " still includes " .. include)
            dangling = dangling + 1
        end
    end
end

print(string.format("win32: %d files removed, %d files changed (%d lines of branches and conditions), %d CMake files changed (%d lines)",
    removed, changed, branchLines, cmakeChanged, cmakeLines))
os.exit(dangling == 0 and 0 or 1)
