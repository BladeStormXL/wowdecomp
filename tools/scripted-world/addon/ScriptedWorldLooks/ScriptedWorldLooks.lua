-- What an addon sees of the look of units, written down inside each event, in the order the client gives the events
-- out. The scene reads the lines and puts them in its trace: two clients that answer the same write the same lines.
ScriptedWorldLooks_Loaded = "loaded"
ScriptedWorldLooks_Lines = {}

local function add(text)
    local lines = ScriptedWorldLooks_Lines
    lines[#lines + 1] = text
end

local function arguments(...)
    local parts = {}

    for index = 1, select("#", ...) do
        parts[#parts + 1] = tostring((select(index, ...)))
    end

    return table.concat(parts, "|")
end

-- What the script functions answer about the look of a unit.
local function look(unit)
    if type(unit) ~= "string" or not UnitExists(unit) then
        return ""
    end

    local text = string.format(": %s, dead %s, sex %s", tostring(UnitName(unit)), tostring(UnitIsDead(unit)), tostring(UnitSex(unit)))

    if unit == "player" then
        text = text .. string.format(", mounted %s, form %s, chest %s, main hand %s", tostring(IsMounted()), tostring(GetShapeshiftForm()), tostring(GetInventoryItemID("player", 5)),
            tostring(GetInventoryItemID("player", 16)))
    end

    return text
end

local frame = CreateFrame("Frame")

for _, event in ipairs({
    "UNIT_MODEL_CHANGED", "UNIT_PORTRAIT_UPDATE", "UNIT_INVENTORY_CHANGED", "PLAYER_EQUIPMENT_CHANGED", "UPDATE_SHAPESHIFT_FORM", "UPDATE_SHAPESHIFT_FORMS", "UNIT_AURA", "PLAYER_DEAD", "PLAYER_ALIVE",
    "PLAYER_UNGHOST", "UNIT_DISPLAYPOWER", "COMPANION_UPDATE", "PLAYER_TARGET_CHANGED", "PLAYER_FOCUS_CHANGED", "UNIT_FLAGS", "UNIT_DYNAMIC_FLAGS", "PLAYER_FLAGS_CHANGED", "UNIT_NAME_UPDATE",
}) do
    frame:RegisterEvent(event)
end

frame:SetScript("OnEvent", function(self, event, ...)
    add(string.format("%s %s%s", event, arguments(...), look((...))))
end)
