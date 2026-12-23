-- Loaded by the client as any addon: what runs here is not secure code.
ScriptedWorldEcho_Loaded = "loaded"
ScriptedWorldEcho_Secure = issecure() and "secure" or "tainted"

-- The scene writes a text in ScriptedWorldEcho_Ask; the addon sends it itself at the next frame, so that the call
-- comes from the addon and not from the scene.
local frame = CreateFrame("Frame")

frame:SetScript("OnUpdate", function()
    local text = ScriptedWorldEcho_Ask

    if text then
        ScriptedWorldEcho_Ask = nil
        ScriptedWorldEcho_Sent = (ScriptedWorldEcho_Sent or 0) + 1
        SendAddonMessage("SWE", text, "WHISPER", "Echo")
    end
end)
