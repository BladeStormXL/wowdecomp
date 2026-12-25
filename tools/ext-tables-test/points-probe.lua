-- The kept functions and the widgets in the real client, with tables_probe.dll as the extension host: in the login
-- interface (glue-check.sh adds this file to it) and in the game interface (game-check.sh loads it as an addon).
-- Every widget of the interface is set against its own script methods. One line each through ProbeLog.
local where = GlueParent and "glue" or "game"
local failures = 0

local function say(text)
    ProbeLog("points " .. where .. ": " .. text)
end

local function check(ok, what)
    if not ok then
        failures = failures + 1
    end

    say((ok and "ok " or "FAIL ") .. what)
end

-- What the table answers about one object against what its methods answer; nil when all is the same.
local function differs(object)
    local widget = ProbeWidget(object)

    if widget == 0 then
        return "no number"
    end

    local alive, kind, name, parent, shown, visible, has, left, bottom, width, height, scale, alpha = ProbeRead(widget)

    if not alive or ProbeWidget(object) ~= widget then
        return "alive"
    end

    if kind ~= object:GetObjectType() or not ProbeIsType(widget, kind) or not ProbeIsType(widget, kind:upper()) or ProbeIsType(widget, "NoSuchType") then
        return "type"
    end

    if name ~= object:GetName() then
        return "name"
    end

    local owner = object.GetParent and object:GetParent()

    if parent ~= (owner and ProbeWidget(owner) or 0) then
        return "parent"
    end

    if ProbePush(widget) ~= object then
        return "push"
    end

    if shown ~= (object.IsShown ~= nil and object:IsShown() == 1) then
        return "shown"
    end

    if visible ~= (object.IsVisible ~= nil and object:IsVisible() == 1) then
        return "visible"
    end

    local l, b, w, h

    if object.GetRect then
        l, b, w, h = object:GetRect()
    end

    if has ~= (l ~= nil) then
        return "rect"
    end

    if has and (left ~= ProbeFloat(l) or bottom ~= ProbeFloat(b) or width ~= ProbeFloat(w) or height ~= ProbeFloat(h)) then
        return "rect numbers"
    end

    if scale ~= (object.GetEffectiveScale and ProbeFloat(object:GetEffectiveScale()) or 0) then
        return "scale"
    end

    if alpha ~= (object.GetAlpha and ProbeFloat(object:GetAlpha()) or 0) then
        return "alpha"
    end
end

-- Every object reached from the frames of the interface: regions, children, title regions, fonts, animation groups
-- and their animations.
local function walk()
    local seen, kinds, count, bad, rects = {}, {}, 0, 0, 0
    local visit

    local function each(...)
        for i = 1, select("#", ...) do
            local object = select(i, ...)

            if object then
                visit(object)
            end
        end
    end

    visit = function(object)
        if seen[object] then
            return
        end

        seen[object] = true
        count = count + 1
        local kind = object:GetObjectType()
        kinds[kind] = (kinds[kind] or 0) + 1
        local what = differs(object)

        if what then
            bad = bad + 1

            if bad <= 10 then
                say("FAIL " .. kind .. " " .. tostring(object:GetName()) .. " differs: " .. what)
            end
        end

        if object.GetRect and object:GetRect() then
            rects = rects + 1
        end

        if object.GetRegions then
            each(object:GetRegions())
        end

        if object.GetChildren then
            each(object:GetChildren())
        end

        if object.GetTitleRegion then
            each(object:GetTitleRegion())
        end

        if object.GetFontObject then
            each(object:GetFontObject())
        end

        if object.GetAnimationGroups then
            each(object:GetAnimationGroups())
        end

        if object.GetAnimations then
            each(object:GetAnimations())
        end
    end

    local frame = EnumerateFrames()

    while frame do
        visit(frame)
        frame = EnumerateFrames(frame)
    end

    local names = {}

    for kind, number in pairs(kinds) do
        names[#names + 1] = kind .. " " .. number
    end

    table.sort(names)

    if bad > 0 then
        failures = failures + 1
    end

    say((bad == 0 and "ok " or "FAIL ") .. "every widget against its methods: " .. count .. " widgets, " .. rects .. " with a rectangle, " .. bad .. " differ (" .. table.concat(names, ", ") .. ")")
end

-- Widgets made here, one of each kind the table knows.
local function made()
    local parent = GlueParent or UIParent
    local frame = CreateFrame("Frame", "PointsFrame", parent)
    frame:SetWidth(120)
    frame:SetHeight(40)
    frame:SetPoint("CENTER", 10, 20)
    frame:SetAlpha(0.75)
    local texture = frame:CreateTexture("PointsTexture", "ARTWORK")
    texture:SetAllPoints(frame)
    texture:SetTexture(1, 0, 0)
    texture:SetAlpha(0.5)
    local font = CreateFont("PointsFont")
    font:SetFont("Fonts\\FRIZQT__.TTF", 12)
    font:SetTextColor(1, 1, 1, 0.25)
    local text = frame:CreateFontString("PointsText", "OVERLAY")
    text:SetFontObject(font)
    text:SetPoint("LEFT", 4, 0)
    text:SetText("points")
    local group = frame:CreateAnimationGroup("PointsGroup")
    local animation = group:CreateAnimation("Alpha", "PointsAnimation")
    local hidden = CreateFrame("Frame", nil, parent)
    hidden:SetAllPoints(parent)
    hidden:Hide()
    local child = CreateFrame("Button", "PointsChild", hidden)
    child:SetWidth(30)
    child:SetHeight(30)
    child:SetPoint("TOPLEFT", 5, -5)
    local scaled = CreateFrame("Frame", nil, frame)
    scaled:SetScale(1.5)
    scaled:SetWidth(10)
    scaled:SetHeight(10)
    scaled:SetPoint("BOTTOMRIGHT", -3, 3)
    local unnamed = CreateFrame("Frame")
    local hiddenTexture = child:CreateTexture()
    hiddenTexture:SetAllPoints(child)

    local all = { frame = frame, texture = texture, font = font, text = text, group = group, animation = animation, hidden = hidden, child = child, scaled = scaled, unnamed = unnamed, hiddenTexture = hiddenTexture }
    local good = true

    for name, object in pairs(all) do
        local what = differs(object)

        if what then
            good = false
            say("FAIL " .. name .. " differs: " .. what)
        end
    end

    check(good, "a frame, a texture, a font string, a font, an animation group, an animation: each as its methods say")

    local function read(object)
        return ProbeRead(ProbeWidget(object))
    end

    local _, kind, name, _, shown, visible, has, _, _, width, _, scale, alpha = read(frame)
    check(kind == "Frame" and name == "PointsFrame" and shown and visible == (frame:IsVisible() == 1) and has and width > 0 and scale > 0 and alpha == ProbeFloat(frame:GetAlpha()) and alpha > 0.7 and alpha < 0.8, "a frame: " .. tostring(kind) .. " " .. tostring(name) .. " width " .. tostring(width) .. " scale " .. tostring(scale) .. " alpha " .. tostring(alpha))
    _, kind, name, _, shown, _, has, _, _, _, _, scale, alpha = read(texture)
    check(kind == "Texture" and name == "PointsTexture" and shown and has and scale == 0 and alpha == ProbeFloat(texture:GetAlpha()) and alpha > 0.4 and alpha < 0.6, "a texture: alpha " .. tostring(alpha))
    _, kind, _, _, shown, _, has, _, _, width = read(text)
    check(kind == "FontString" and shown and has and width > 0, "a font string: width " .. tostring(width))
    _, kind, name, parent, shown, visible, has, _, _, _, _, scale, alpha = read(font)
    check(kind == "Font" and name == "PointsFont" and parent == 0 and not shown and not visible and not has and scale == 0 and alpha == ProbeFloat(font:GetAlpha()) and alpha > 0.2 and alpha < 0.3, "a font: alpha " .. tostring(alpha))
    _, kind, name, parent, shown, _, has = read(group)
    check(kind == "AnimationGroup" and name == "PointsGroup" and parent == ProbeWidget(frame) and not shown and not has, "an animation group, its parent the frame")
    _, kind, name, parent = read(animation)
    check(kind == "Alpha" and name == "PointsAnimation" and parent == ProbeWidget(group) and ProbeIsType(ProbeWidget(animation), "animation"), "an animation, its parent the group")
    _, kind, name, parent, shown, visible, has = read(child)
    check(kind == "Button" and parent == ProbeWidget(hidden) and shown and not visible and has and ProbeIsType(ProbeWidget(child), "frame") and ProbeIsType(ProbeWidget(child), "REGION"), "the child of a hidden frame: shown, not visible")
    _, _, _, _, shown, visible = read(hiddenTexture)
    check(shown and not visible, "the texture of that child: shown, not visible")
    _, _, name, parent, _, _, has, _, _, width, _, scale = read(scaled)
    check(name == nil and parent == ProbeWidget(frame) and has and scale == ProbeFloat(frame:GetEffectiveScale() * 1.5) and width == ProbeFloat(select(3, scaled:GetRect())), "a scaled frame without a name: scale " .. tostring(scale) .. " width " .. tostring(width))
    _, kind, name, parent, shown, visible, has = read(unnamed)
    check(kind == "Frame" and name == nil and parent == 0 and shown and not has, "a frame without a name, a parent or an anchor: no rectangle")

    -- A size changed and not laid out yet: the rectangle asked through the table is the new one, as GetRect's.
    frame:SetWidth(200)
    local _, _, _, _, _, _, has2, _, _, width2 = read(frame)
    check(has2 and width2 > width and width2 == ProbeFloat(select(3, frame:GetRect())), "a pending layout is done first")
    frame:Hide()
    check(not select(5, read(frame)) and not select(6, read(texture)) and select(5, read(texture)), "hidden: the frame is not shown, its texture is shown and not visible")
    frame:Show()
    return frame
end

-- Kept functions: called with arguments, the taint of the code that kept them, errors to the error handler.
local function kept(frame)
    local seen
    local number = ProbeKeep(function(a, b)
        seen = tostring(a + b) .. (issecure() and " secure" or " tainted") .. tostring(this) .. tostring(event)
    end)
    check(number ~= 0 and ProbeCall(number, 0, 3, 4) == 1, "a kept function is called: " .. tostring(seen))
    check(seen == "7" .. (issecure() and " secure" or " tainted") .. "nilnil", "it runs with the security of the code that kept it, and no global is set")

    local handler = geterrorhandler()
    local errors, last = 0
    seterrorhandler(function(message)
        errors = errors + 1
        last = message
    end)
    local raising = ProbeKeep(function() error("kept raised") end)
    check(ProbeCall(raising, 0) == 0 and errors == 1 and tostring(last):find("kept raised") ~= nil, "a kept function that raises: 0, the error handler once")
    check(ProbeCall(number, 1) == 0 and errors == 2 and ProbeCall(number, 3) == 0 and errors == 3, "push raises, push answers too many: 0 through the error handler")
    seterrorhandler(handler)

    local own
    own = ProbeKeep(function()
        ProbeDrop(own)
        seen = "dropped itself " .. ProbeCall(own, 0)
    end)
    check(ProbeCall(own, 0) == 1 and seen == "dropped itself 0" and ProbeCall(own, 0) == 0, "a function drops itself while it runs")
    ProbeDrop(raising)
    ProbeDrop(number)
    check(ProbeCall(number, 0) == 0 and ProbeCall(raising, 0) == 0, "dropped functions are not called")

    local co = coroutine.wrap(function()
        local inner = ProbeKeep(function(a) seen = "coroutine " .. a end)
        coroutine.yield(inner)
        return ProbeCall(inner, 0, 5), ProbeWidget(frame) == ProbeWidget(PointsFrame) and ProbePush(ProbeWidget(frame)) == frame
    end)
    local inner = co()
    local result, same = co()
    check(inner ~= 0 and result == 1 and seen == "coroutine 5" and same, "kept and called from a coroutine, a widget asked from it")
    ProbeDrop(inner)

    -- A frame that can be called, kept as it is, and values forwarded to it from a coroutine.
    local callable = setmetatable({}, { __call = function(self, ...) seen = select("#", ...) .. " " .. tostring(select(3, ...)) .. " " .. tostring(select(5, ...) == frame) end })
    local held = ProbeKeep(callable)
    check(held ~= 0 and ProbeKeep({}) == 0 and ProbeIs(held, callable) and not ProbeIs(held, {}), "a table with __call is kept, and known again")
    local forwarded = coroutine.wrap(function(...) return ProbeForward(held, true, ...) end)("a", nil, frame)
    check(forwarded == 1 and seen == "5 a true", "values forwarded from a coroutine, after those the host pushed: " .. tostring(seen))
    ProbeDrop(held)

    -- The host itself: numbers made up, wrong indexes, another thread. It keeps one function and one widget.
    local calls = 0
    ProbeDo("points", function() calls = calls + 1 end, frame)
    ProbeDo("threads")
    ProbeDo("points-alive")
    check(calls == 5, "the host called the function it kept " .. calls .. " times")
end

-- Objects of the host, an entry of a table, a global read raw.
local function objects()
    -- In a function of its own: what its frame held is gone when it returns.
    local function used()
        local object = ProbeObject()
        local number = object:Number()
        check(type(object) == "userdata" and number ~= 0 and getmetatable(object) == false and object:Add(5) == 15, "an object with methods")
        check(not pcall(function() object.field = 1 end) and object.field == nil and object:__gc() == number, "no field can be written, and a method is no metamethod")
        check(rawequal(ProbeObjectDo("push", number), object), "the same value each time")
        check(not pcall(object.Add, {}, 5) and not pcall(object.Add, newproxy(), 5), "another value is not an object")
        return number
    end

    local function known(number)
        return ProbeObjectDo("push", number):Number() == number
    end

    local number = used()
    local ended = ProbeObjectDo("ended")
    collectgarbage()
    check(ProbeObjectDo("alive", number) == 0 and ProbeObjectDo("push", number) == nil and ProbeObjectDo("hold", number) == 0 and ProbeObjectDo("ended") >= ended + 1, "over once no script holds it")

    number = (function() return ProbeObject(true):Number() end)()
    collectgarbage()
    check(ProbeObjectDo("alive", number) == 1 and known(number), "alive while the host holds it")
    ProbeObjectDo("release", number)
    collectgarbage()
    check(ProbeObjectDo("alive", number) == 0, "over once the host lets go")

    for i = 1, 20000 do
        ProbeObject()
    end

    ProbeDo("object")
    check(ProbeLib.Add(40, 2) == 42 and issecurevariable("ProbeLib") and issecurevariable(ProbeLib, "Add"), "an entry of a table")
    PROBE_POINTS = "of " .. where
    local value, kind = ProbeGlobal("PROBE_POINTS")
    local none, nothing = ProbeGlobal("PROBE_NO_SUCH_GLOBAL")
    check(value == PROBE_POINTS and kind == 4 and none == nil and nothing == 0, "a global read raw")
end

local ok, message = pcall(function()
    kept(made())
    objects()
end)

if not ok then
    failures = failures + 1
    say("FAIL the checks stopped: " .. tostring(message))
end

-- Once the interface is on the screen: every widget of it. In the game, the host then loads the interface again and
-- finds the numbers of the first load dead.
local waited, walked = 0, false

function PointsWalk()
    if walked then
        return
    end

    walked = true
    local done, why = pcall(walk)

    if not done then
        failures = failures + 1
        say("FAIL the walk stopped: " .. tostring(why))
    end

    say("END " .. (failures == 0 and "PASS" or "FAIL " .. failures))
end

local watcher = CreateFrame("Frame")
watcher:SetScript("OnUpdate", function(self, elapsed)
    waited = waited + elapsed

    if not walked and waited > (GlueParent and 1 or 4) then
        PointsWalk()

        if not GlueParent then
            ProbeDo("reload")
        end
    end
end)
