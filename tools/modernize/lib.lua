-- Shared by the steps: the list of files, reading and writing in binary mode, lines with their own ends, and a scanner
-- that finds comments and literals in C++ text.
local lib = {}

function lib.read(path)
    local file = io.open(path, "rb")
    if not file then return nil end
    local data = file:read("*a")
    file:close()
    return data
end

function lib.write(path, data)
    local file = assert(io.open(path, "wb"), "cannot write " .. path)
    file:write(data)
    file:close()
end

-- A list file: one entry a line, '#' starts a comment.
function lib.readList(path)
    local list = {}
    for line in assert(lib.read(path), "cannot read " .. path):gmatch("[^\r\n]+") do
        line = line:gsub("%s*#.*$", ""):gsub("^%s+", ""):gsub("%s+$", "")
        if line ~= "" then list[#list + 1] = line end
    end
    return list
end

-- A glob with '*' (inside a folder) and '**' (across folders) as a Lua pattern over the whole path.
local function globPattern(glob)
    local pattern = glob:gsub("[%^%$%(%)%%%.%[%]%+%-%?]", "%%%0")
    pattern = pattern:gsub("%*%*", "\1"):gsub("%*", "[^/]*"):gsub("\1", ".*")
    return "^" .. pattern .. "$"
end

function lib.matcher(globs)
    local patterns = {}
    for index, glob in ipairs(globs) do patterns[index] = globPattern(glob) end
    return function(path)
        for _, pattern in ipairs(patterns) do
            if path:find(pattern) then return true end
        end
        return false
    end
end

lib.sources = { h = true, hpp = true, cpp = true, inl = true }
lib.headers = { h = true, hpp = true }
lib.cmake = { ["CMakeLists.txt"] = true, cmake = true }

-- The files of the tree that the steps may change: the tracked files given by the caller (separated by NUL), without
-- those of exclude.txt. Sorted, so that every run walks them in the same order.
function lib.files(listPath, toolDir, kinds)
    local excluded = lib.matcher(lib.readList(toolDir .. "/exclude.txt"))
    local files = {}
    for path in assert(lib.read(listPath), "cannot read " .. listPath):gmatch("[^%z]+") do
        local extension = path:match("%.([%w_]+)$")
        local name = path:match("[^/]+$")
        if (kinds[extension] or kinds[name]) and not excluded(path) then files[#files + 1] = path end
    end
    table.sort(files)
    return files
end

-- Splits text into lines; each keeps its own end ("\r\n", "\n" or none for the last one), so that a file is written
-- back with the ends it had, mixed ones included.
function lib.lines(text)
    local lines, position = {}, 1
    while position <= #text do
        local stop = text:find("\n", position, true) or #text
        local line = text:sub(position, stop)
        position = stop + 1
        local body, ending = line:match("^(.-)(\r?\n?)$")
        lines[#lines + 1] = { text = body, ending = ending }
    end
    return lines
end

local function blank(line)
    return not line.text:find("%S")
end

-- Joins the lines that are kept. A line with .drop is left out. Where lines were dropped, a blank line that would
-- follow another blank line, start the file or end it is dropped too: the gap closes without a doubled blank line.
function lib.join(lines)
    local out, gap, previous = {}, false, nil
    for _, line in ipairs(lines) do
        if line.drop then
            gap = true
        elseif gap and blank(line) and (previous == nil or blank(previous)) then
            -- stays in the gap
        else
            out[#out + 1] = line
            previous = line
            gap = false
        end
    end
    if gap then
        while #out > 0 and blank(out[#out]) do out[#out] = nil end
    end
    local parts = {}
    for index, line in ipairs(out) do parts[index] = line.text .. line.ending end
    return table.concat(parts)
end

-- Scans C++ text. Returns the comments, as { first, last, line = true or false } with byte positions, and a function
-- that tells whether a byte position lies inside a comment or a string literal.
function lib.scan(text)
    local comments, spans = {}, {}
    local position, size = 1, #text
    while true do
        local start = text:find("[/\"']", position)
        if not start then break end
        local char = text:sub(start, start)
        if char == "/" then
            local next = text:sub(start + 1, start + 1)
            if next == "/" then
                -- To the end of the line; a backslash before the line end continues the comment.
                local stop = start
                while true do
                    local lineEnd = text:find("\n", stop, true) or (size + 1)
                    local last = lineEnd - 1
                    if text:sub(last, last) == "\r" then last = last - 1 end
                    if text:sub(last, last) == "\\" and lineEnd <= size then
                        stop = lineEnd + 1
                    else
                        stop = last
                        break
                    end
                end
                comments[#comments + 1] = { first = start, last = stop, line = true }
                spans[#spans + 1] = comments[#comments]
                position = stop + 1
            elseif next == "*" then
                local _, stop = text:find("*/", start + 2, true)
                stop = stop or size
                comments[#comments + 1] = { first = start, last = stop, line = false }
                spans[#spans + 1] = comments[#comments]
                position = stop + 1
            else
                position = start + 1
            end
        elseif char == '"' then
            local prefix = text:sub(math.max(1, start - 4), start - 1)
            local raw = prefix:match("([%w_]*)$")
            if raw == "R" or raw == "LR" or raw == "uR" or raw == "UR" or raw == "u8R" then
                local delimiter = text:match("^([^%(%s\\]*)%(", start + 1)
                local stop
                if delimiter then
                    _, stop = text:find(")" .. delimiter .. '"', start + 1, true)
                end
                stop = stop or start
                spans[#spans + 1] = { first = start, last = stop }
                position = stop + 1
            else
                local stop = start + 1
                while true do
                    stop = text:find('[\\"\n]', stop) or (size + 1)
                    if text:sub(stop, stop) ~= "\\" then break end
                    stop = stop + 2
                end
                spans[#spans + 1] = { first = start, last = stop }
                position = stop + 1
            end
        else
            -- A quote between two digits separates digits (1'000'000): not a literal.
            local before, after = text:sub(start - 1, start - 1), text:sub(start + 1, start + 1)
            if before:find("%x") and after:find("%x") and text:sub(start + 2, start + 2) ~= "'" then
                position = start + 1
            else
                local stop = start + 1
                while true do
                    stop = text:find("[\\'\n]", stop) or (size + 1)
                    if text:sub(stop, stop) ~= "\\" then break end
                    stop = stop + 2
                end
                spans[#spans + 1] = { first = start, last = stop }
                position = stop + 1
            end
        end
    end
    local function inside(at)
        local low, high = 1, #spans
        while low <= high do
            local middle = math.floor((low + high) / 2)
            local span = spans[middle]
            if at <= span.first then
                high = middle - 1
            elseif at > span.last then
                low = middle + 1
            else
                return true
            end
        end
        return false
    end
    return comments, inside
end

-- The byte position of the start of each line of lib.lines(text).
function lib.offsets(lines)
    local offsets, position = {}, 1
    for index, line in ipairs(lines) do
        offsets[index] = position
        position = position + #line.text + #line.ending
    end
    return offsets
end

-- The line that holds a byte position.
function lib.lineAt(offsets, at)
    local low, high = 1, #offsets
    while low < high do
        local middle = math.floor((low + high + 1) / 2)
        if offsets[middle] <= at then low = middle else high = middle - 1 end
    end
    return low
end

-- The preprocessor directive of a line of code, and what follows it: "ifndef", "FOO_H".
function lib.directive(text)
    local name, rest = text:match("^%s*#%s*([%a_]+)(.*)$")
    return name, rest
end

-- Rewrites a file when its text changed. Returns true when it did.
function lib.update(path, old, new)
    if old == new then return false end
    lib.write(path, new)
    return true
end

return lib
