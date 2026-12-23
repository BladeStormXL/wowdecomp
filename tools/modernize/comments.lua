-- comments.lua <tool folder> <root> <file list>: removes the comments that comment-marks.lua describes.
local toolDir, root, listPath = arg[1], arg[2], arg[3]
package.path = toolDir .. "/?.lua;" .. package.path
local lib = require("lib")
local marks = require("comment-marks")

local changed, linesGone, trailingGone, membersGone = 0, 0, 0, 0
local left = {}
for _, path in ipairs(lib.files(listPath, toolDir, lib.sources)) do
    local full = root .. "/" .. path
    local text = lib.read(full)
    if text then
        local lines = lib.lines(text)
        local offsets = lib.offsets(lines)
        local comments = lib.scan(text)
        -- From the last comment to the first, so that a cut does not move the comments still to come on the line.
        for index = #comments, 1, -1 do
            local comment = comments[index]
            local number = lib.lineAt(offsets, comment.first)
            local line = lines[number]
            local column = comment.first - offsets[number] + 1
            local stop = comment.last - offsets[number] + 1
            if stop <= #line.text and not line.drop then
                local before = line.text:sub(1, column - 1)
                if comment.line then
                    local body = line.text:sub(column + 2):gsub("^%s+", ""):gsub("%s+$", "")
                    if not before:find("%S") then
                        if marks.wholeLine(body) then
                            line.drop = true
                            linesGone = linesGone + 1
                        end
                    elseif marks.trailing(body) then
                        line.text = before:gsub("%s+$", "")
                        trailingGone = trailingGone + 1
                    end
                    if not line.drop and line.text:find("//", column, true) then
                        for _, word in ipairs(marks.leftovers) do
                            if body:find("^" .. word .. "%f[^%w_]") then left[word] = (left[word] or 0) + 1 end
                        end
                    end
                else
                    local body = line.text:sub(column + 2, stop - 2):gsub("^%s+", ""):gsub("%s+$", "")
                    local after = line.text:sub(stop + 1)
                    if not before:find("%S") and after:find("^[ \t]+%S") and marks.member(body) then
                        line.text = before .. after:gsub("^[ \t]+", "")
                        membersGone = membersGone + 1
                    end
                end
            end
        end
        if lib.update(full, text, lib.join(lines)) then changed = changed + 1 end
    end
end
print(string.format("comments: %d files changed, %d lines removed, %d comments after code removed, %d member marks removed",
    changed, linesGone, trailingGone, membersGone))
for _, word in ipairs(marks.leftovers) do
    if left[word] then print(string.format("comments: %d comments that start with %s say more and stay", left[word], word)) end
end
