-- What an addon sees of the threat of units, of the rounds of a fight and of vehicles, written down inside each event,
-- in the order the client gives the events out. The scene reads the lines and puts them in its trace: two clients that
-- answer the same write the same lines.
ScriptedWorldRare_Loaded = "loaded"
ScriptedWorldRare_Lines = {}

local function add(text)
    local lines = ScriptedWorldRare_Lines
    lines[#lines + 1] = text
end

local function list(...)
    local parts = {}

    for index = 1, select("#", ...) do
        parts[#parts + 1] = tostring((select(index, ...)))
    end

    return #parts > 0 and table.concat(parts, "|") or "nothing"
end

local function arguments(first, ...)
    local parts = {}

    for index = first, select("#", ...) do
        parts[#parts + 1] = tostring((select(index, ...)))
    end

    return table.concat(parts, "|")
end

-- Who is asked about, and the units whose threat lists are read.
local units = { "player", "pet", "focus", "targettarget" }
local mobs = { "target", "focus", "pettarget" }

local function threat(why)
    for _, unit in ipairs(units) do
        if UnitExists(unit) then
            local text = string.format("%s threat of %s (%s): situation %s", why, unit, tostring(UnitName(unit)), list(UnitThreatSituation(unit)))

            for _, mob in ipairs(mobs) do
                if UnitExists(mob) then
                    text = text .. string.format("; on %s (%s): %s, detailed %s", mob, tostring(UnitName(mob)), list(UnitThreatSituation(unit, mob)), list(UnitDetailedThreatSituation(unit, mob)))
                end
            end

            add(text)
        end
    end
end

local function vehicle(why, unit)
    if not UnitExists(unit) then
        add(string.format("%s %s: no such unit", why, unit))
        return
    end

    local text = string.format("%s %s (%s): in vehicle %s, using %s, controlling %s, has vehicle interface %s, skin %s, seats %s", why, unit, tostring(UnitName(unit)), tostring(UnitInVehicle(unit)),
        tostring(UnitUsingVehicle(unit)), tostring(UnitControllingVehicle(unit)), tostring(UnitHasVehicleUI(unit)), tostring(UnitVehicleSkin(unit)), tostring(UnitVehicleSeatCount(unit)))

    for seat = 1, (UnitVehicleSeatCount(unit) or 0) do
        text = text .. string.format("; seat %d: %s", seat, list(UnitVehicleSeatInfo(unit, seat)))
    end

    add(text)
end

local function ownVehicle(why)
    add(string.format("%s: can exit %s, can switch seats %s, aim adjustable %s, aim angle %s, of its range %s, pet %s, vehicle %s", why, tostring(CanExitVehicle()), tostring(CanSwitchVehicleSeats()),
        tostring(IsVehicleAimAngleAdjustable()), string.format("%.4f", VehicleAimGetAngle() or 0), string.format("%.4f", VehicleAimGetNormAngle() or 0),
        tostring(UnitName("pet")), tostring(UnitName("vehicle"))))
end

local frame = CreateFrame("Frame")

local threatEvents = { UNIT_THREAT_LIST_UPDATE = true, UNIT_THREAT_SITUATION_UPDATE = true }
local fightEvents = { UNIT_COMBAT = true, PLAYER_ENTER_COMBAT = true, PLAYER_LEAVE_COMBAT = true, PLAYER_REGEN_DISABLED = true, PLAYER_REGEN_ENABLED = true, UNIT_ATTACK = true }
local vehicleEvents = {
    UNIT_ENTERING_VEHICLE = true, UNIT_ENTERED_VEHICLE = true, UNIT_EXITING_VEHICLE = true, UNIT_EXITED_VEHICLE = true, VEHICLE_UPDATE = true, VEHICLE_PASSENGERS_CHANGED = true,
    VEHICLE_ANGLE_UPDATE = true, VEHICLE_POWER_SHOW = true, VEHICLE_ANGLE_SHOW = true, PLAYER_GAINS_VEHICLE_DATA = true, PLAYER_LOSES_VEHICLE_DATA = true, UNIT_PET = true,
}

for _, events in ipairs({ threatEvents, fightEvents, vehicleEvents }) do
    for event in pairs(events) do
        frame:RegisterEvent(event)
    end
end

frame:RegisterEvent("COMBAT_LOG_EVENT_UNFILTERED")
frame:RegisterEvent("PLAYER_TARGET_CHANGED")
frame:RegisterEvent("PLAYER_FOCUS_CHANGED")
frame:RegisterEvent("UNIT_SPELLCAST_SUCCEEDED")
frame:RegisterEvent("UNIT_AURA")

frame:SetScript("OnEvent", function(self, event, ...)
    if event == "COMBAT_LOG_EVENT_UNFILTERED" then
        -- The first argument is the time of the day.
        add(string.format("%s %s", event, arguments(2, ...)))
    elseif threatEvents[event] or event == "PLAYER_TARGET_CHANGED" or event == "PLAYER_FOCUS_CHANGED" then
        add(string.format("%s %s", event, arguments(1, ...)))
        threat(event)
    elseif vehicleEvents[event] then
        add(string.format("%s %s", event, arguments(1, ...)))
        local unit = (...)

        if type(unit) == "string" and event ~= "VEHICLE_UPDATE" then
            vehicle(event, unit)
        end

        ownVehicle(event)
    else
        add(string.format("%s %s", event, arguments(1, ...)))
    end
end)

-- The scene writes what it wants to know in ScriptedWorldRare_Ask: "threat", or "ride" and unit names with spaces
-- between them. It is answered at the next frame, outside any event.
frame:SetScript("OnUpdate", function()
    local asked = ScriptedWorldRare_Ask

    if not asked then
        return
    end

    ScriptedWorldRare_Ask = nil
    local what, rest = string.match(asked, "^(%S+)%s*(.*)$")

    if what == "threat" then
        threat("asked")
    elseif what == "ride" then
        for unit in string.gmatch(rest, "%S+") do
            vehicle("asked", unit)
        end

        ownVehicle("asked")
    end
end)
