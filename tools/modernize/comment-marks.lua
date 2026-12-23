-- The comments that the "comments" step removes. Each function gets the text of one comment, without its "//" or
-- "/* */" and without the spaces around it, and answers whether the whole comment is such a mark. A comment that says
-- more than the mark is not matched and stays as it is.
local marks = {}

-- "0x00401000", "[0x00401000, 0x00402000]", "0x00401000<int, 16>".
local function addresses(text)
    text = text:gsub("%b<>", "")
    text = text:match("^%[(.*)%]$") or text
    for item in (text .. ", "):gmatch("(.-), ") do
        if not item:find("^0x%x+$") then return false end
    end
    return text ~= ""
end

-- "[0x00401000->0x00402000, ...]".
local function inlineSites(text)
    text = text:match("^%[(.*)%]$") or text
    for item in (text .. ", "):gmatch("(.-), ") do
        if not item:find("^0x%x+%->0x%x+$") then return false end
    end
    return text ~= ""
end

-- The build this client is made from; a comment about it is not a quote of another build.
local own = { ["3.3.5"] = true, ["12340"] = true }

-- "(File.cpp:12)": where an assertion stands. Other words in parentheses say something and keep the comment.
local place = "%([%w_%-/%.]+%.%a+:%d+%)"

-- '3.0: "index < m_count"', '12213 (BitField.h:106): "..."', '3.0: "..." (File.cpp:12).': the version or build number
-- of another build, then nothing but the text of one of its assertions and where it stands.
local function versionQuote(text)
    local version, rest = text:match("^([%d%.]+): (.*)$")
    if not version then version, rest = text:match("^([%d%.]+) " .. place .. ": (.*)$") end
    if not version or own[version] then return false end
    if not (version:find("^%d+%.%d+[%d%.]*$") or version:find("^%d%d%d%d%d$")) then return false end
    rest = rest:gsub("%.$", ""):gsub(" " .. place .. "$", "")
    if rest:sub(1, 1) ~= '"' then return false end
    local position = 2
    while position <= #rest do
        local char = rest:sub(position, position)
        if char == "\\" then
            position = position + 2
        elseif char == '"' then
            return position == #rest
        else
            position = position + 1
        end
    end
    return false
end

-- A comment alone on its line: the line goes.
function marks.wholeLine(text)
    if text == "OFFSET" or text == "STATIC" or text == "INLINED" then return true end
    local kind, rest = text:match("^(%u+): (.*)$")
    if kind == "OFFSET" or kind == "STATIC" then return addresses(rest) end
    if kind == "VERIFY" then return rest:find("^%x+ %l+$") ~= nil end
    if kind == "INLINED" then return inlineSites(rest) end
    if kind == "TOOL" then return rest:find("^[%d%.]+ 0x%x+%.?$") ~= nil end
    if text == "INLINED (name inferred)" or text == "INLINED (inferred)" then return true end
    return versionQuote(text)
end

-- A comment after code: the comment and the spaces before it go.
function marks.trailing(text)
    if text == "INLINED" or text == "INLINED (name inferred)" or text == "INLINED (inferred)" then return true end
    return versionQuote(text)
end

-- A block comment before a member: "0004", "13BC4", "0008+T", "----". The comment and the space after it go.
function marks.member(text)
    text = text:gsub("%+T$", "")
    return text == "----" or text:find("^%x%x%x%x%x?$") ~= nil
end

-- What the step counts in the comments it leaves, for a look by hand.
marks.leftovers = { "OFFSET", "VERIFY", "STATIC", "INLINED" }

return marks
