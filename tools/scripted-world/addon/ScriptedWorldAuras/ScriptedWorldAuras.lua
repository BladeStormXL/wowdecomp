-- What an addon sees of the auras and the casts of the units, written down inside each event, in the order the client
-- gives the events out. The scene reads the lines and puts them in its trace: two clients that answer the same write
-- the same lines.
ScriptedWorldAuras_Loaded = "loaded"
ScriptedWorldAuras_Lines = {}
ScriptedWorldAuras_Events = 0
ScriptedWorldAuras_AuraEvents = 0
ScriptedWorldAuras_CastEvents = 0
ScriptedWorldAuras_LogEvents = 0
ScriptedWorldAuras_LastCount = 0

local tokens = { "player", "target", "focus", "pet" }

local function add(text)
    local lines = ScriptedWorldAuras_Lines
    lines[#lines + 1] = text
end

local function now()
    return math.floor(GetTime() * 1000 + 0.5)
end

-- A time of the client's clock, in seconds, as milliseconds from now: the clock itself is not the same in two runs.
local function fromNow(seconds)
    if not seconds or seconds == 0 then
        return tostring(seconds)
    end

    return string.format("%+d", math.floor(seconds * 1000 + 0.5) - now())
end

-- The same for a time in milliseconds.
local function msFromNow(ms)
    if not ms then
        return "nil"
    end

    return string.format("%+d", math.floor(ms + 0.5) - now())
end

local function auraText(name, rank, icon, count, kind, duration, expires, caster, stealable, consolidate, spellId)
    if not name then
        return nil
    end

    return string.format("%s|%s|%s|x%s|%s|%s|%s|%s|%s|%s|%s", name, tostring(rank), tostring(icon), tostring(count), tostring(kind), tostring(duration), fromNow(expires), tostring(caster),
        tostring(stealable), tostring(consolidate), tostring(spellId)), spellId, name, rank
end

-- Every aura a function gives for a filter, one line each.
local function full(why, unit, label, call, filter)
    local count = 0

    for index = 1, 300 do
        local text = auraText(call(unit, index, filter))

        if not text then
            break
        end

        count = count + 1
        add(string.format("%s %s %s %d: %s", why, unit, label, index, text))
    end

    return count
end

-- The spells a function gives for a filter, on one line.
local function ids(unit, call, filter)
    local found = {}

    for index = 1, 300 do
        local text, spellId = auraText(call(unit, index, filter))

        if not text then
            break
        end

        found[#found + 1] = tostring(spellId)
    end

    return #found .. " [" .. table.concat(found, " ") .. "]"
end

local filters = {
    "HELPFUL|PLAYER", "HARMFUL|PLAYER", "HELPFUL|RAID", "HARMFUL|RAID", "HELPFUL|CANCELABLE", "HELPFUL|NOT_CANCELABLE", "HARMFUL|CANCELABLE", "HARMFUL|NOT_CANCELABLE",
}

local function auras(why, unit)
    if not UnitExists(unit) then
        add(string.format("%s %s: no such unit", why, unit))
        return
    end

    add(string.format("%s %s is %s %s", why, unit, tostring(UnitGUID(unit)), tostring(UnitName(unit))))
    local helpful = full(why, unit, "UnitAura", UnitAura, nil)
    local harmful = full(why, unit, "UnitAura HARMFUL", UnitAura, "HARMFUL")
    ScriptedWorldAuras_LastCount = helpful + harmful
    add(string.format("%s %s UnitBuff %s, UnitDebuff %s", why, unit, ids(unit, UnitBuff, nil), ids(unit, UnitDebuff, nil)))

    for _, filter in ipairs(filters) do
        add(string.format("%s %s UnitAura %s %s", why, unit, filter, ids(unit, UnitAura, filter)))
    end

    add(string.format("%s %s UnitBuff RAID %s, UnitDebuff RAID %s, UnitBuff PLAYER %s, UnitDebuff PLAYER %s", why, unit, ids(unit, UnitBuff, "RAID"), ids(unit, UnitDebuff, "RAID"),
        ids(unit, UnitBuff, "PLAYER"), ids(unit, UnitDebuff, "PLAYER")))

    -- By name: the first buff and the first debuff, asked for again by their name and their rank.
    local text, _, name, rank = auraText(UnitBuff(unit, 1))

    if text then
        add(string.format("%s %s UnitBuff by name: %s; with rank: %s; UnitAura by name: %s; UnitDebuff by this name: %s", why, unit, tostring(auraText(UnitBuff(unit, name))),
            tostring(auraText(UnitBuff(unit, name, rank))), tostring(auraText(UnitAura(unit, name))), tostring(auraText(UnitDebuff(unit, name)))))
    end

    text, _, name, rank = auraText(UnitDebuff(unit, 1))

    if text then
        add(string.format("%s %s UnitDebuff by name: %s; with rank: %s; UnitAura HARMFUL by name: %s", why, unit, tostring(auraText(UnitDebuff(unit, name))),
            tostring(auraText(UnitDebuff(unit, name, rank))), tostring(auraText(UnitAura(unit, name, rank, "HARMFUL")))))
    end
end

local function cast(why, unit)
    if not UnitExists(unit) then
        add(string.format("%s %s: no such unit", why, unit))
        return
    end

    local name, rank, text, icon, start, finish, trade, id, locked = UnitCastingInfo(unit)

    if name then
        add(string.format("%s %s UnitCastingInfo: %s|%s|%s|%s|%s|%s|%s|%s|%s", why, unit, name, tostring(rank), tostring(text), tostring(icon), msFromNow(start), msFromNow(finish), tostring(trade),
            tostring(id), tostring(locked)))
    else
        add(string.format("%s %s UnitCastingInfo: nothing", why, unit))
    end

    name, rank, text, icon, start, finish, trade, locked = UnitChannelInfo(unit)

    if name then
        add(string.format("%s %s UnitChannelInfo: %s|%s|%s|%s|%s|%s|%s|%s", why, unit, name, tostring(rank), tostring(text), tostring(icon), msFromNow(start), msFromNow(finish), tostring(trade),
            tostring(locked)))
    else
        add(string.format("%s %s UnitChannelInfo: nothing", why, unit))
    end
end

local function arguments(first, ...)
    local parts = {}

    for index = first, select("#", ...) do
        parts[#parts + 1] = tostring((select(index, ...)))
    end

    return table.concat(parts, "|")
end

local frame = CreateFrame("Frame")

for _, event in ipairs({
    "UNIT_AURA", "UNIT_PET", "PLAYER_TARGET_CHANGED", "PLAYER_FOCUS_CHANGED", "COMBAT_LOG_EVENT_UNFILTERED",
    "UNIT_SPELLCAST_SENT", "UNIT_SPELLCAST_START", "UNIT_SPELLCAST_STOP", "UNIT_SPELLCAST_FAILED", "UNIT_SPELLCAST_FAILED_QUIET", "UNIT_SPELLCAST_INTERRUPTED",
    "UNIT_SPELLCAST_DELAYED", "UNIT_SPELLCAST_SUCCEEDED", "UNIT_SPELLCAST_CHANNEL_START", "UNIT_SPELLCAST_CHANNEL_UPDATE", "UNIT_SPELLCAST_CHANNEL_STOP",
    "UNIT_SPELLCAST_INTERRUPTIBLE", "UNIT_SPELLCAST_NOT_INTERRUPTIBLE",
}) do
    frame:RegisterEvent(event)
end

frame:SetScript("OnEvent", function(self, event, ...)
    ScriptedWorldAuras_Events = ScriptedWorldAuras_Events + 1

    if event == "COMBAT_LOG_EVENT_UNFILTERED" then
        -- The first argument is the time of the day.
        ScriptedWorldAuras_LogEvents = ScriptedWorldAuras_LogEvents + 1
        add(string.format("%s %s", event, arguments(2, ...)))
        local source, _, _, dest = select(3, ...)

        -- What the functions answer while the line of the combat log is given out, for who it is about.
        for _, unit in ipairs(tokens) do
            local guid = UnitGUID(unit)

            if guid and (guid == dest or guid == source) then
                add(string.format("%s %s UnitBuff %s, UnitDebuff %s", event, unit, ids(unit, UnitBuff, nil), ids(unit, UnitDebuff, nil)))
                cast(event, unit)
            end
        end
    elseif event == "UNIT_AURA" then
        ScriptedWorldAuras_AuraEvents = ScriptedWorldAuras_AuraEvents + 1
        add(string.format("%s %s", event, arguments(1, ...)))
        auras(event, (...))
        cast(event, (...))
    elseif event == "PLAYER_TARGET_CHANGED" or event == "PLAYER_FOCUS_CHANGED" then
        local unit = event == "PLAYER_TARGET_CHANGED" and "target" or "focus"
        add(string.format("%s %s", event, arguments(1, ...)))
        auras(event, unit)
        cast(event, unit)
    elseif event == "UNIT_PET" then
        add(string.format("%s %s", event, arguments(1, ...)))
        auras(event, "pet")
        cast(event, "pet")
    else
        ScriptedWorldAuras_CastEvents = ScriptedWorldAuras_CastEvents + 1
        add(string.format("%s %s", event, arguments(1, ...)))
        local unit = (...)

        if type(unit) ~= "string" then
            return
        end

        cast(event, unit)
        add(string.format("%s %s UnitBuff %s, UnitDebuff %s", event, unit, ids(unit, UnitBuff, nil), ids(unit, UnitDebuff, nil)))
    end
end)

-- The scene writes unit names in ScriptedWorldAuras_Ask, with spaces between them: what the functions answer for each
-- at the next frame, outside any event.
frame:SetScript("OnUpdate", function()
    local asked = ScriptedWorldAuras_Ask

    if asked then
        ScriptedWorldAuras_Ask = nil

        for unit in string.gmatch(asked, "%S+") do
            auras("asked", unit)
            cast("asked", unit)
        end
    end
end)
