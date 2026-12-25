-- What an addon sees of the name plates: the children of the world frame that look like one, in the order the client
-- gives them. Each frame, what changed since the frame before is written down: the order, and for each plate its
-- place, its depth, its level, its alpha, its bars, its texts and its textures. The scene reads the lines and puts
-- them in its trace: two clients that show the same plates write the same lines.
ScriptedWorldPlates_Loaded = "loaded"
ScriptedWorldPlates_Lines = {}
ScriptedWorldPlates_Shown = 0
ScriptedWorldPlates_Seen = 0
-- The time the lines are counted from, set by the scene at each of its steps.
ScriptedWorldPlates_Since = GetTime()

local plates = {}   -- in the order they were first seen
local numbers = {}  -- the place of a plate in this list
local others = {}   -- children of the world frame that are no plate
local hooked = {}
local lastOrder

local function add(format, ...)
    local lines = ScriptedWorldPlates_Lines
    lines[#lines + 1] = string.format("%+d ", math.floor((GetTime() - ScriptedWorldPlates_Since) * 1000 + 0.5)) .. string.format(format, ...)
end

-- Several values as one text, numbers with all the digits a float has.
local function join(...)
    local parts = {}

    for index = 1, select("#", ...) do
        local value = select(index, ...)
        parts[index] = type(value) == "number" and string.format("%.9g", value) or tostring(value)
    end

    return table.concat(parts, " ")
end

local function isPlate(frame)
    if frame:GetName() then
        return false
    end

    local region = frame:GetRegions()
    return region and region:GetObjectType() == "Texture" and region:GetTexture() == "Interface\\TargetingFrame\\UI-TargetingFrame-Flash"
end

local function nameOf(plate)
    for _, region in ipairs(plate.regions) do
        if region:GetObjectType() == "FontString" then
            return tostring(region:GetText())
        end
    end
end

local function newPlate(frame)
    local plate = { frame = frame, regions = { frame:GetRegions() }, bars = { frame:GetChildren() }, last = {} }
    plates[#plates + 1] = plate
    numbers[frame] = #plates
    local number = #plates
    add("plate %d is new: %d regions, %d children", number, #plate.regions, #plate.bars)

    -- What runs inside the call that shows or hides a plate.
    if not hooked[frame] then
        hooked[frame] = true

        for _, script in ipairs({ "OnShow", "OnHide" }) do
            frame:HookScript(script, function()
                add("plate %d %s: %s", numbers[frame], script, nameOf(plates[numbers[frame]]))
            end)
        end
    end
end

local function look(plate, number)
    local frame, last, changed = plate.frame, plate.last, nil

    local function field(name, value)
        if last[name] ~= value then
            last[name] = value
            changed = changed or {}
            changed[#changed + 1] = name .. "=" .. value
        end
    end

    field("shown", join(frame:IsShown(), frame:IsVisible()))

    -- A plate put aside keeps what it showed: nothing of it is seen.
    if frame:IsShown() then
        field("rect", join(frame:GetRect()))
        field("depth", join(frame:GetDepth(), frame:GetEffectiveDepth()))
        field("level", join(frame:GetFrameStrata(), frame:GetFrameLevel()))
        field("alpha", join(frame:GetAlpha(), frame:GetEffectiveAlpha()))

        for index, bar in ipairs(plate.bars) do
            field("bar" .. index, join(bar:IsShown(), bar:GetValue(), bar:GetMinMaxValues()))
            field("bar" .. index .. " color", join(bar:GetStatusBarColor()))
            field("bar" .. index .. " level", join(bar:GetFrameLevel()))
        end

        for index, region in ipairs(plate.regions) do
            local label = "region" .. index

            if region:GetObjectType() == "FontString" then
                field(label, join(region:IsShown(), region:GetText()))
                field(label .. " color", join(region:GetTextColor()))
            else
                field(label, join(region:IsShown(), region:GetTexture()))
                field(label .. " color", join(region:GetVertexColor()))
                field(label .. " coords", join(region:GetTexCoord()))
            end
        end
    end

    if changed then
        add("plate %d %s", number, table.concat(changed, "; "))
    end
end

local frame = CreateFrame("Frame")

frame:SetScript("OnUpdate", function()
    -- The scene asks for everything again, as if the plates were seen for the first time.
    if ScriptedWorldPlates_Again then
        ScriptedWorldPlates_Again = nil
        ScriptedWorldPlates_Lines = {}
        plates, numbers, lastOrder = {}, {}, nil
    end

    local order = {}
    local shown = 0

    for index, child in ipairs({ WorldFrame:GetChildren() }) do
        if not numbers[child] and not others[child] then
            if isPlate(child) then
                newPlate(child)
            else
                others[child] = true
            end
        end

        if numbers[child] then
            order[#order + 1] = index .. ":" .. numbers[child]

            if child:IsShown() then
                shown = shown + 1
            end
        end
    end

    order = table.concat(order, " ")

    if order ~= lastOrder then
        lastOrder = order
        add("the plates among the children of the world frame: %s", order)
    end

    ScriptedWorldPlates_Shown = shown
    ScriptedWorldPlates_Seen = #plates

    for number, plate in ipairs(plates) do
        look(plate, number)
    end

    -- The scene asks for the place of the plate of a unit, by its name: the middle of it, as parts of the screen.
    local asked = ScriptedWorldPlates_Find

    if asked then
        ScriptedWorldPlates_Find = nil
        ScriptedWorldPlates_FoundX = nil
        ScriptedWorldPlates_FoundY = nil

        for _, plate in ipairs(plates) do
            if plate.frame:IsShown() and nameOf(plate) == asked then
                local x, y = plate.frame:GetCenter()
                local scale = plate.frame:GetEffectiveScale() / UIParent:GetEffectiveScale()
                ScriptedWorldPlates_FoundX = x * scale / UIParent:GetWidth()
                ScriptedWorldPlates_FoundY = y * scale / UIParent:GetHeight()
            end
        end
    end
end)

for _, event in ipairs({ "PLAYER_TARGET_CHANGED", "UPDATE_MOUSEOVER_UNIT", "CURSOR_UPDATE", "PLAYER_ENTERING_WORLD", "PLAYER_LEAVING_WORLD" }) do
    frame:RegisterEvent(event)
end

frame:SetScript("OnEvent", function(self, event)
    add("%s: target %s, mouse over %s, %d plates shown", event, tostring(UnitName("target")), tostring(UnitName("mouseover")), ScriptedWorldPlates_Shown)
end)
