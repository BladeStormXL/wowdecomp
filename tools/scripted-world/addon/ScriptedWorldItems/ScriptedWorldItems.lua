-- What an addon sees of the items: every event with its arguments, in the order the client gives them out, and what the
-- script functions and the tooltips answer when the scene asks. The scene reads the lines and puts them in its trace:
-- two clients that answer the same write the same lines.
ScriptedWorldItems_Loaded = "loaded"
ScriptedWorldItems_Lines = {}

local function add(text)
    local lines = ScriptedWorldItems_Lines
    lines[#lines + 1] = text
end

local function text(value)
    if type(value) == "number" and value ~= math.floor(value) then
        return string.format("%.3f", value)
    elseif type(value) == "table" then
        local parts = {}

        for key, one in pairs(value) do
            parts[#parts + 1] = tostring(key) .. "=" .. text(one)
        end

        table.sort(parts)
        return "{" .. table.concat(parts, ",") .. "}"
    end

    return (tostring(value):gsub("|", "!"):gsub("\n", "/"))
end

local function list(...)
    local parts = {}

    for index = 1, select("#", ...) do
        parts[#parts + 1] = text((select(index, ...)))
    end

    return #parts > 0 and table.concat(parts, "; ") or "nothing"
end

-- The answer of a function by its name, or its error.
local function ask(name, ...)
    local answers = { pcall(_G[name], ...) }
    local count = select("#", unpack(answers, 1, table.maxn(answers)))
    return string.format("%s = %s", name, list(unpack(answers, 2, count)))
end

-- When a cooldown began is a time of the clock: only whether there is one is written.
local function cooldown(name, ...)
    local start, duration, enable = _G[name](...)
    return string.format("%s = %s; %s; %s", name, start and (start > 0 and "running" or "none") or "nil", text(duration), text(enable))
end

local tip

local function tooltip(what, method, ...)
    if not tip then
        tip = CreateFrame("GameTooltip", "ScriptedWorldItemsTip", UIParent, "GameTooltipTemplate")
    end

    tip:SetOwner(UIParent, "ANCHOR_NONE")
    local answers = { pcall(tip[method], tip, ...) }
    local parts = {}

    for line = 1, tip:NumLines() do
        local left, right = _G["ScriptedWorldItemsTipTextLeft" .. line], _G["ScriptedWorldItemsTipTextRight" .. line]
        local r, g, b = left:GetTextColor()
        parts[#parts + 1] = string.format("[%s ~ %s %02X%02X%02X]", text(left:GetText()), right:IsShown() and text(right:GetText()) or "", r * 255 + 0.5, g * 255 + 0.5, b * 255 + 0.5)
    end

    local textures = {}

    for index = 1, 10 do
        local texture = _G["ScriptedWorldItemsTipTexture" .. index]

        if texture and texture:IsShown() then
            textures[#textures + 1] = text(texture:GetTexture())
        end
    end

    add(string.format("tooltip of %s: answers %s, item %s; %s; textures %s", what, list(unpack(answers, 2, table.maxn(answers))), list(tip:GetItem()), table.concat(parts, " "), table.concat(textures, " ")))
    tip:Hide()
end

local function bagSlot(bag, slot)
    local link = GetContainerItemLink(bag, slot)

    if not link then
        return
    end

    add(string.format("bag %d slot %d: %s, %s, %s, %s, %s, %s", bag, slot, ask("GetContainerItemInfo", bag, slot), ask("GetContainerItemID", bag, slot), ask("GetContainerItemDurability", bag, slot),
        ask("GetContainerItemGems", bag, slot), ask("GetContainerItemQuestInfo", bag, slot), cooldown("GetContainerItemCooldown", bag, slot)))
    local money, honor, arena, count, seconds = GetContainerItemPurchaseInfo(bag, slot)

    if money then
        add(string.format("bag %d slot %d was bought: %s", bag, slot, list(money, honor, arena, count, seconds)))

        for index = 1, count or 0 do
            add(string.format("  with %s", ask("GetContainerItemPurchaseItem", bag, slot, index)))
        end
    end

    tooltip(string.format("bag %d slot %d", bag, slot), "SetBagItem", bag, slot)
end

local function wornSlot(unit, slot)
    if not GetInventoryItemLink(unit, slot) and not GetInventoryItemID(unit, slot) then
        return
    end

    add(string.format("%s slot %d: %s, %s, %s, %s, %s, %s, %s, %s, %s", unit, slot, ask("GetInventoryItemLink", unit, slot), ask("GetInventoryItemID", unit, slot), ask("GetInventoryItemTexture", unit, slot),
        ask("GetInventoryItemCount", unit, slot), ask("GetInventoryItemQuality", unit, slot), ask("GetInventoryItemBroken", unit, slot), ask("GetInventoryItemDurability", slot),
        ask("IsInventoryItemLocked", slot), cooldown("GetInventoryItemCooldown", unit, slot)))
    add(string.format("%s slot %d gems: %s", unit, slot, ask("GetInventoryItemGems", slot)))
    tooltip(string.format("%s slot %d", unit, slot), "SetInventoryItem", unit, slot)
end

local function bag(index)
    add(string.format("bag %d: %s, %s, %s, %s", index, ask("GetContainerNumSlots", index), ask("GetContainerNumFreeSlots", index), ask("GetContainerFreeSlots", index), ask("GetBagName", index)))

    for slot = 1, GetContainerNumSlots(index) or 0 do
        bagSlot(index, slot)
    end
end

local function money()
    add(string.format("money %s, repair of all %s, weapon enchants %s, cursor %s, has item %s", text(GetMoney()), list(GetRepairAllCost()), list(GetWeaponEnchantInfo()), list(GetCursorInfo()), text(CursorHasItem())))
end

function ScriptedWorldItems_Bags(first, last)
    for index = first, last do
        bag(index)
    end

    money()
end

function ScriptedWorldItems_Slot(index, slot)
    bagSlot(index, slot)
    money()
end

function ScriptedWorldItems_Worn(unit, first, last)
    for slot = first, last do
        wornSlot(unit, slot)
    end
end

-- What is asked of an item by its name, its number or its link.
function ScriptedWorldItems_ByName(...)
    for index = 1, select("#", ...) do
        local item = (select(index, ...))
        add(string.format("item %s: %s, %s, %s, %s, %s", text(item), ask("GetItemInfo", item), ask("GetItemCount", item), ask("GetItemCount", item, true), ask("GetItemCount", item, true, true), ask("GetItemSpell", item)))
        add(string.format("item %s: %s, %s, %s, %s, %s, %s, %s, %s, %s", text(item), ask("IsEquippedItem", item), ask("IsUsableItem", item), ask("IsConsumableItem", item), ask("IsEquippableItem", item), ask("IsCurrentItem", item),
            ask("GetItemFamily", item), ask("GetItemIcon", item), ask("IsHelpfulItem", item), cooldown("GetItemCooldown", item)))
    end
end

function ScriptedWorldItems_Merchant()
    add(string.format("merchant: %s, %s, %s", ask("GetMerchantNumItems"), ask("GetNumBuybackItems"), ask("CanMerchantRepair")))

    for index = 1, GetMerchantNumItems() do
        add(string.format("merchant item %d: %s, %s, %s", index, ask("GetMerchantItemInfo", index), ask("GetMerchantItemLink", index), ask("GetMerchantItemMaxStack", index)))
        tooltip("merchant item " .. index, "SetMerchantItem", index)
    end

    for index = 1, GetNumBuybackItems() do
        add(string.format("sold item %d: %s, %s", index, ask("GetBuybackItemInfo", index), ask("GetBuybackItemLink", index)))
        tooltip("sold item " .. index, "SetBuybackItem", index)
    end

    money()
end

function ScriptedWorldItems_Sockets()
    add(string.format("sockets: %s, %s, %s, %s", ask("GetSocketItemInfo"), ask("GetNumSockets"), ask("GetSocketItemRefundable"), ask("GetSocketItemBoundTradeable")))

    for index = 1, GetNumSockets() or 0 do
        add(string.format("socket %d: %s, %s, %s, %s, %s", index, ask("GetSocketTypes", index), ask("GetExistingSocketInfo", index), ask("GetExistingSocketLink", index), ask("GetNewSocketInfo", index), ask("GetNewSocketLink", index)))
        tooltip("gem in place " .. index, "SetExistingSocketGem", index)
        tooltip("gem to put " .. index, "SetSocketGem", index)
    end

    tooltip("the item with sockets", "SetSocketedItem")
end

function ScriptedWorldItems_Trade()
    for index = 1, 7 do
        add(string.format("trade %d: %s, %s, %s, %s", index, ask("GetTradePlayerItemInfo", index), ask("GetTradePlayerItemLink", index), ask("GetTradeTargetItemInfo", index), ask("GetTradeTargetItemLink", index)))
        tooltip("own trade item " .. index, "SetTradePlayerItem", index)
        tooltip("their trade item " .. index, "SetTradeTargetItem", index)
    end
end

function ScriptedWorldItems_Text()
    add(string.format("text: %s, %s, %s, %s, %s, %s", ask("ItemTextGetItem"), ask("ItemTextGetCreator"), ask("ItemTextGetMaterial"), ask("ItemTextGetPage"), ask("ItemTextGetText"), ask("ItemTextHasNextPage")))
end

function ScriptedWorldItems_Sets()
    add(string.format("sets: %s, %s", ask("GetNumEquipmentSets"), ask("CanUseEquipmentSets")))

    for index = 1, GetNumEquipmentSets() do
        local name = GetEquipmentSetInfo(index)
        add(string.format("set %s: %s, %s, %s, %s", text(name), ask("GetEquipmentSetInfo", index), ask("GetEquipmentSetItemIDs", name), ask("GetEquipmentSetLocations", name), ask("EquipmentSetContainsLockedItems", name)))
        tooltip("set " .. text(name), "SetEquipmentSet", name)
    end

    add(ask("GetInventoryItemsForSlot", INVSLOT_CHEST or 5, {}))
end

function ScriptedWorldItems_Actions(first, last)
    for index = first, last do
        if HasAction(index) then
            add(string.format("action %d: %s, %s, %s, %s, %s, %s, %s, %s", index, ask("GetActionInfo", index), ask("GetActionCount", index), ask("GetActionTexture", index), ask("IsUsableAction", index), ask("IsEquippedAction", index),
                ask("IsConsumableAction", index), ask("IsCurrentAction", index), cooldown("GetActionCooldown", index)))
            tooltip("action " .. index, "SetAction", index)
        end
    end
end

function ScriptedWorldItems_Mail()
    add(ask("GetNumStationeries"))
    for index = 1, 3 do
        add(string.format("mail %d: %s, %s", index, ask("GetSendMailItem", index), ask("GetSendMailItemLink", index)))
        tooltip("mail item " .. index, "SetSendMailItem", index)
    end
end

function ScriptedWorldItems_Auction()
    add(ask("GetAuctionSellItemInfo"))
    tooltip("auction item", "SetAuctionSellItem")
end

local frame = CreateFrame("Frame")
frame:RegisterAllEvents()

-- What depends on the time the client takes for something, or on the mouse: the portrait waits for the files of the model.
local unheard = {
    COMBAT_LOG_EVENT = true, COMBAT_LOG_EVENT_UNFILTERED = true, WORLD_MAP_UPDATE = true, UPDATE_MOUSEOVER_UNIT = true, MODIFIER_STATE_CHANGED = true, ADDON_LOADED = true,
    MINIMAP_PING = true, UPDATE_WORLD_STATES = true, WORLD_STATE_UI_TIMER_UPDATE = true, CVAR_UPDATE = true,
    UNIT_PORTRAIT_UPDATE = true,
}

frame:SetScript("OnEvent", function(self, event, ...)
    if not unheard[event] then
        add(string.format("%s %s", event, select("#", ...) > 0 and list(...) or ""))
    end
end)
