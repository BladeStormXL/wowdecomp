-- Added to the login interface by glue-check.sh: it uses what tables_probe.dll registered and says what it sees.
ProbeLog("glue: the file runs, ProbeAdd(40, 2) = " .. tostring(ProbeAdd(40, 2)) .. ", secure " .. tostring(ProbeSecure()))

local ok, message = pcall(ProbeFail, "glue error")
ProbeLog("glue: error " .. tostring(ok) .. " " .. tostring(message))
ProbeLog("glue: PROBE_LOADS " .. tostring(PROBE_LOADS) .. ", AccountLoginUI " .. type(AccountLoginUI))

local seen = 0
local frame = CreateFrame("Frame")
frame:RegisterEvent("PROBE_EVENT")
frame:SetScript("OnEvent", function(self, event, a, b)
    seen = seen + 1
    ProbeLog("glue: event " .. seen .. " " .. tostring(event) .. " " .. tostring(a) .. " " .. tostring(b) .. ", secure " .. tostring(issecure()))

    -- The second one from the host: leave, so that the client closes as a player closes it. The widgets of the screen
    -- are checked first, if the frames came faster than the wait of points-probe.lua.
    if a == 42 and seen >= 3 then
        if PointsWalk then
            PointsWalk()
        end

        QuitGame()
    end
end)

ProbeLog("glue: signal answers index " .. tostring(ProbeSignal("PROBE_EVENT", 7, "from the script")))
ProbeDo("index")
ProbeDo("net")
ProbeDo("execute")
ProbeDo("files")
ProbeDo("threads")
