# Debug and developer commands

This page lists the console commands, CVars and Lua functions that only exist when the client is built with
`WOWDECOMP_DEBUG_FEATURES`. They come from debug code that was stripped from the 3.3.5
retail build. Most were recovered from 0.5.3, where the code was still compiled in.

Retail console commands (`port`, `worldport`, `perf` and the like) are not listed here. They are always compiled.

Status values:

- **works**: implemented.
- **no-op**: implemented, but does nothing on purpose (same as 0.5.3).
- **stub**: registered, but the handler is still a TODO.
- **flag only**: sets a world flag that nothing reads yet.

Open the console with the `~` key (`²` on AZERTY keyboards).

## Rendering / graphics device (`WoW/Source/Client_Debug.cpp`, DEBUG)

| Command | Status | Notes |
|---|---|---|
| `light` | works | Toggles lighting. |
| `fog` | works | Toggles fog. |
| `DepthTest` | works | Toggles the depth test. |
| `DepthSet` | works | Toggles depth writes. |
| `culling` | works | Toggles back-face culling. |
| `dblbuffer` | works | Toggles double buffering. |
| `resxy`, `resmode`, `bitdepth`, `3dapi` | no-op | Empty in 0.5.3 too. |
| `showbounds [box]` | works | Toggles the bounding sphere, or the box with `box`, on the tracked object's model, or on the player's model if nothing is tracked. Uses the Gxu debug-draw module. |
| `showhittest` | works | Toggles the geometry object picking tests (half transparent red) on the tracked object's model, or on the player's model if nothing is tracked. From 0.8 and 0.9.1, which registered it (0.5.3 did not). Their models had separate hit-test shapes; the M2 format has none, and 3.3.5 picks an object by its model's skinned render triangles (skipping batches flagged not to be hit-tested), so that is what it shows. The collision mesh has its own display (`showCollision`). |
| `showunselectable [red green blue]` | untested | Draws the geometry cursor picking skips (M2 batches flagged no-hit-test) on the tracked object's model, or the player's, half transparent, in yellow or the given color (0..255 each); again with no color turns it off. 0.5.3 recolored such geosets in `ModelShowUnselectable`, which nothing called; the command name is the port's. |
| `loc`, `dloc`, `tloc` | stub | Prints or sets the player location. |
| `facing`, `dfacing` | stub | Prints or sets the facing. |
| `drawlog`, `animlog` | stub | M2 render/animation logs (0.5.3 wrote RenderLog.txt and AnimLog.txt). |
| `motionBlend`, `mem`, `forceanim`, `resetanim`, `dirwtf` | stub | |
| `debugTargetInfo` (CVar) | stub | No callback yet. |
| `showGUIDs` (CVar) | stub | No callback yet. |
| `ErrorFileLog` (CVar) | stub | |

## World (`WoW/Source/WorldClient/World_Debug.cpp`, DEBUG)

| Command | Status | Notes |
|---|---|---|
| `showTerrain` | works | Toggles terrain. |
| `showDoodads` | works | Toggles doodads. |
| `showMapObjs` | works | Toggles WMOs. |
| `showMapObjLight` | works | Toggles WMO lighting. |
| `showMapObjTex` | works | Toggles WMO textures. |
| `waterShow` / `showWater` | works | Toggles water. |
| `showPortals` | works | Draws WMO portals. |
| `portalVis` | works | Toggles portal culling. |
| `showTris` | works | Wireframe. |
| `showNormals` | works | Also draws the WMO vertex normals (3.3.5 `CMapObj::RenderNormals`, the 0.9.1 `RenderGroupNormals`). |
| `showQuery` | works | Draws the world collision queries (3.3.5 `TestQueryAdd`, the 0.9.1 `TestQueryRender`). |
| `proj` | works | |
| `detailDoodadTest` | works | |
| `showCollision` | works | Draws the collision mesh (translucent triangles and red face normals) of every drawn M2 that has collision data. |
| `showAABoxes` | works | Draws the collision box (translucent cyan) of every drawn M2 that has collision data. 0.5.3 called this "Terrain doodads AA Box visuals". |
| `showMapObjBSP` | untested | Toggles the 0.5.3 / 0.9.1 WMO BSP display (`CMapObj::RenderGroupBsp`): every WMO group draws its faces by kind, lit and untextured. Render faces are green, detail faces blue, and collision faces translucent red over them. Port addition: `showMapObjBSP collision`, `detail`, `render`, `transition` or `collidable` draws the faces one of the 3.3.5 face renderers selects over the normal rendering (the release build has those renderers but never selects them; on their own they draw only the selected faces, which leaves the rest of the WMO invisible), and `showMapObjBSP normal` goes back to normal rendering. Picking a mode turns the BSP display off; turning the BSP display on overrides the mode. The detail and collision passes are drawn with a small depth bias so that faces lying on other faces don't z-fight. |
| `debugBSP` | flag only | No client reads the bit: 0.5.3 sets it and nothing tests it, and by 0.9.1 the bit had become `CMap::enableTriangleStrips`. |
| `showCrappyBatches` | flag only | No client reads the bit: in 0.5.3 only this command tests it, and nothing in 3.3.5 does. |
| `debugZones` | untested | Draws the terrain outside the player's zone plain white, untextured, as 0.9.1 did. 0.9.1 got the zone map from the server (message 11, one byte per world cell), which 3.3.5 does not have. The port compares the top-level zone of each chunk's area (`AreaTable` parent chain) with the player's zone instead. |
| `groupOnly` | untested | Toggles drawing only the WMO group the camera is in: the portal recursion limit (0.5.3 `CMapObj::maxRLevel`, 3.3.5 `s_maxPortalDepth`) between 0 and 10. |
| `mapObjLightMode` | no effect | Prints the 0.5.3 messages (vertex light / lightmaps) and changes nothing: 0.5.3 toggled an enables bit nothing read, which 3.3.5 reuses for footprints, so the port keeps a flag of its own. |
| `waterMaxLOD`, `waterWaves`, `waterSpecular` | no effect | Store a number (`waterMaxLOD` clamped to 0..4), as 0.5.3 did; nothing in 0.5.3 read those values, and 3.3.5 water has nothing like them. |
| `enumTextures`, `enumTextureGxCache` | stub | |

0.5.3 compiled some of these handlers without registering them (`showTerrain` and the commands after it in
`World_Debug.cpp`). Their command names were made up from the handler names.

## Entity callbacks (`WoW/Source/WorldClient/EntityFrameTrace_Debug.cpp`, port)

The original ran the callback of each entity (game logic: `CGWorldFrame::ObjectEnumProc` and the others registered with
`World::ObjectCreate`) in the middle of the cull that accepted it. The port's cull only fills a set, and the callbacks run
over it afterwards, in the same order. Neither exists in any client; the names are the port's.

| Command | Status | Notes |
|---|---|---|
| `entityLogicDeferred` (CVar) | untested | `1` (default): the callbacks run after the cull. `0`: the original route, each callback in the middle of the cull, to compare by eye. Read once a frame. Only debug-feature builds have the original route. |
| `entityFrameTrace start` | untested | Starts a run of the equivalence check. While it runs with `entityLogicDeferred 1`, the cull records every entity test with what the test read (sphere, flags, cull state, model, parent groups), and each of them is read again at the point where the original would have run the test: just before the callback that follows it. A difference means a callback changed what a later test reads, so the original would have decided otherwise. Frames with `entityLogicDeferred 0` only have the order of the callbacks checked. |
| `entityFrameTrace dump` | untested | Writes the counters of the run so far to `Logs\EntityFrameTrace.log` and goes on. |
| `entityFrameTrace stop` | untested | Ends the run and writes it to `Logs\EntityFrameTrace.log` (appended, one block per run). |

A block of the log gives, for the run: the frames checked, the entity tests and the callback turns, then three
counts and the first 32 lines of each.

- **Mismatches**: an entity changed between its test and the place of that test in the original (both values and the
  last callback that ran are given), or a callback ran out of the cull's order. Expected: 0.
- **Tripwire hits**: during the callbacks, something read the cull state of an entity (`World::QueryObjectVisible`, or
  a `WORLD_QUERY_VISIBLE_OPAQUE` intersection). It now sees the whole cull instead of the part done so far. One line
  per caller, as offsets in the executable to look up in the linker map; each has to be read by hand.
- **Accepted differences**: an entity freed by a callback before its own turn (its callback runs on neither route),
  and an entity created by a callback, which waits for the next frame where the original could accept it in the same
  frame.

## Sky (`WoW/Source/WorldClient/DayNight_Debug.cpp`, DEBUG)

| Command | Status |
|---|---|
| `SkyShow` | untested: `SkyShow 1` shows the sky, anything else hides it (sky, sun, moons, stars, glares; 3.3.5 `DNInfo::m_showSky`) |
| `SkyCloudLayers` | untested: 0 or 1 cloud layers; 3.3.5 has a single layer, so this turns the clouds off or on (`DNClouds::m_enabled`) |
| `SkyCloudDensity` | untested: overrides the cloud density, 0..1; 0 gives it back to the sky data |

## Units / combat (`WoW/Source/Object/ObjectClient/Unit_C_Debug.cpp`, DEBUG)

| Command | Status | Notes |
|---|---|---|
| `DebugTargetPath` (CVar) | works | When set to 1, draws the movement path of the locked target and of the player, as 0.5.3 did (no later client has it). Flying (Catmull-Rom) splines, including taxi flights: green spheres at the control points and a white line along the curve. Ground moves: circles projected on the ground, green at the start and red at every spline point, 1 yard across as in 0.5.3 (no spheres or line in 0.5.3). The port centers the circles on the ground below each point and adds small green spheres inside the circles at the path points (half spheres on the ground) and a white line from start to end draped on the ground. The last path stays drawn after the unit stops, as in 0.5.3. Port addition: while the player rides a boat or zeppelin, its path on the current map is drawn like a flight path. |
| `CombatDebugForceActionOn` / `Off` | stub | |
| `CombatDebugForceActionOtherOn` / `Off` | stub | |
| `CombatDebugShowFlags` | stub | |
| `DumpDeathHoldLogs` | stub | |
| `playercombatlogdebug` | stub | |
| `showEffectsStandalone` (CVar) | stub | |
| `animDebug` | works | Makes the locked target the anim debug target (no target: off), from 0.8. Every animation its model starts is printed to the console, with the 0.8 wording: `**** <time> "<unit>" "<anim>" playing [on bone "<key bone>"]`, with the 0.8 key bone names (the wheel bones, which 0.8 lacked, are named after the 3.3.5 enum). When the model lacks the animation, a `doesn't have "<anim>", falling back to "<anim>"` line comes first. The command name is the port's; 0.8 had the setter without a command. Its queueing and interrupting lines are not ported, because they came from the 0.8 unit animation queue, which 3.3.5 does not have. |

## Sound (`WoW/Source/SoundInterface/SndDebug.cpp`, DEBUG)

| Command | Status |
|---|---|
| `SndDebugPingSound` | stub |
| `SndDebugRoomType` | stub |
| `env` | stub |
| `envlist` | stub |

## UI (DEBUG)

| Command | File | Status |
|---|---|---|
| `PLightEnable`, `PLightInfo`, `PLightOmni`, `PLightAmbColor`, `PLightAmbIntens`, `PLightDirColor`, `PLightDirIntens`, `PLightDirPos` | `UIUtil/PortraitButton_Debug.cpp` | stub. Portrait lighting. |
| `showsmartrects` (CVar) | `UIUtil/SmartScreenRect_Debug.cpp` | stub |
| `SeeIfWorldFrameSucks` | `Ui/WorldFrame_Debug.cpp` | stub |

## Lua functions (`WoW/Source/Ui/GameUI_Scripts.cpp`, DEBUG)

In the release build, these functions are bound to the shared return-0 stub.

| Function | Status | Notes |
|---|---|---|
| `TogglePlayerBounds()` | works | Toggles the bounding sphere on the player model. |
| `ToggleTris()` | no-op | Already a return-0 stub in 0.5.3. |
| `TogglePortals()` | no-op | Already a return-0 stub in 0.5.3. |
| `ToggleCollision()` | no-op | Already a return-0 stub in 0.5.3. |
| `ToggleCollisionDisplay()` | no-op | Already a return-0 stub in 0.5.3. |
| `GetDebugStats()` | stub | |
| `TogglePerformanceDisplay()`, `TogglePerformanceValues()`, `TogglePerformancePause()`, `ResetPerformanceValues()` | stub | |
| `GetExtendedItemInfo()` | stub | Debug-only status is inferred from its name; there is no 0.5.3 reference. |

## 0.8 / 0.9.1 debug features not ported

- `showfootprints`: already a retail 3.3.5 CVar (`CWorldParam::ShowFootprintsCallback`).
- The movement speed and turn rate cheats (0.9.1 `CGUnit_C::OnAllSpeedChangeCheat` / `OnTurnRateChangeCheat`):
  they read the speed from the gamepad axes and send server cheat opcodes, so they need server support.
- The collision toggle (`CMovement::ToggleCollision`): a pending move action the server sends.
