# All the game libraries, the client's own objects (WowClientMain) and the Wow executable.
#
# The libraries do not follow the folders: several of them can have files in one folder. A folder that belongs to one
# library is taken whole (GLOB); in a folder shared by several, each library names its files, so a new .cpp there must
# be added to the list of its library by hand.

# ---- WoWCommon

file(GLOB WOWCOMMON_SOURCES CONFIGURE_DEPENDS
    "entities/appearance/*.cpp"
)
add_library(WoWCommon STATIC
    ${WOWCOMMON_SOURCES}
    entities/game-objects/GameObjectDefs.cpp
    spells/Lightning.cpp
    world/lighting/DayNight.cpp
    world/lighting/LightsAndFog.cpp
    world/time/WowTime.cpp
)

target_include_directories(WoWCommon
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- Battlenet

file(GLOB BATTLENET_SOURCES CONFIGURE_DEPENDS
    "network/battlenet/*.cpp"
    "network/battlenet/bsn/*.cpp"
    "network/battlenet/tumor/*.cpp"
)
add_library(Battlenet STATIC
    ${BATTLENET_SOURCES}
    network/win32/Battlenet.cpp
    network/win64/Battlenet.cpp
)

target_include_directories(Battlenet
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- Console

add_library(Console STATIC
    app/console/ConsoleClient.cpp
    app/console/ConsoleDevice.cpp
)

target_include_directories(Console
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Console
    PRIVATE
        freetype
)

# ---- ConsoleDevice

add_library(ConsoleDevice STATIC
    app/console/ConsoleDetect.cpp
)

target_include_directories(ConsoleDevice
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- DB

file(GLOB DB_SOURCES CONFIGURE_DEPENDS
    "data/records/*.cpp"
)
add_library(DB STATIC
    ${DB_SOURCES}
    data/cache/CreatureStats_C.cpp
    data/cache/DBCache.cpp
    data/cache/DBCacheInstances.cpp
    data/cache/GameObjectStats_C.cpp
    data/db/DBClient.cpp
    data/db/WowClientDB.cpp
    data/db/sdbItemSubclass.cpp
)

target_include_directories(DB
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- Ecs

# The world of entities and the host of the extension tables. It knows nothing of the game classes, and it alone sees
# flecs.
file(GLOB ECS_SOURCES CONFIGURE_DEPENDS
    "ecs/*.cpp"
)
add_library(Ecs STATIC
    ${ECS_SOURCES}
)

target_include_directories(Ecs
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Ecs
    PRIVATE
        flecs
)

# ---- Extensions

# The tables the client gives to its extension host DLL (ext_tables.h), and what tells them of the client.
file(GLOB EXTENSIONS_SOURCES CONFIGURE_DEPENDS
    "extensions/*.cpp"
)
add_library(Extensions STATIC
    ${EXTENSIONS_SOURCES}
)

target_include_directories(Extensions
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- Game

file(GLOB GAME_SOURCES CONFIGURE_DEPENDS
    "data/names/*.cpp"
    "sound/voice/*.cpp"
    "world/post-effects/*.cpp"
)
add_library(Game STATIC
    ${GAME_SOURCES}
    app/GameCallback.cpp
    data/db/tables.cpp
    entities/effects/CDrawBowString.cpp
    entities/effects/ViolenceLevels.cpp
    entities/effects/ViolenceLevels_CVar.cpp
    entities/effects/WeaponTrails.cpp
    entities/game-objects/ShipPath.cpp
    network/win32/WardenClient.cpp
    network/win64/WardenClient.cpp
    ui/character/RandomSeed.cpp
    ui/loot/Loot.cpp
    ui/map/Minimap.cpp
    ui/world-overlay/PlayerName.cpp
    ui/world-overlay/WorldText.cpp
    world/lighting/DNInfo.cpp
    world/shadows/ProjectTex.cpp
    world/shadows/shadow.cpp
    world/time/GameTime.cpp
    world/time/GameTime_C.cpp
)

target_include_directories(Game
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Game
    PUBLIC
        pcreposix
        freetype
)

# ---- Glue

file(GLOB GLUE_SOURCES CONFIGURE_DEPENDS
    "ui/character-select/*.cpp"
    "ui/login/*.cpp"
    "ui/login/win32/*.cpp"
    "ui/login/win64/*.cpp"
)
add_library(Glue STATIC
    ${GLUE_SOURCES}
)

target_include_directories(Glue
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- Magic

add_library(Magic STATIC
    spells/ItemCooldowns.cpp
    spells/Spell.cpp
    spells/SpellCast.cpp
    spells/SpellTable.cpp
    spells/SpellVisuals.cpp
    spells/SpellVisuals_CVar.cpp
    spells/Spell_C.cpp
)

target_include_directories(Magic
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- LiquidSystem

add_library(LiquidSystem STATIC
    world/liquid/LiquidData.cpp
    world/liquid/LiquidMaterials.cpp
    world/liquid/LiquidProcTextures.cpp
    world/liquid/LiquidSystem.cpp
)

target_include_directories(LiquidSystem
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- Minigame

add_library(Minigame STATIC
    ui/minigames/Minigame_c.cpp
)

target_include_directories(Minigame
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- Net

add_library(Net STATIC
    network/connection/NetClient.cpp
    network/connection/NetInternal.cpp
)

target_include_directories(Net
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Net
    PUBLIC
        ws2_32
        wsock32
)

# ---- Object

file(GLOB OBJECT_SOURCES CONFIGURE_DEPENDS
    "entities/corpses/*.cpp"
    "entities/items/*.cpp"
    "entities/movement/*.cpp"
    "entities/objects/*.cpp"
    "entities/players/*.cpp"
    "entities/units/*.cpp"
    "entities/vehicles/*.cpp"
)
add_library(Object STATIC
    ${OBJECT_SOURCES}
    data/cache/ArenaTeamCache.cpp
    data/cache/CGPetition.cpp
    data/cache/CreatureStats.cpp
    data/cache/DanceCache.cpp
    data/cache/GameObjectStats.cpp
    data/cache/GuildStats.cpp
    data/cache/GuildStats_C.cpp
    data/cache/ItemName.cpp
    data/cache/ItemStats.cpp
    data/cache/ItemTextCache.cpp
    data/cache/NPCText.cpp
    data/cache/PageTextCache.cpp
    data/cache/QuestCache.cpp
    entities/effects/Effect_C.cpp
    entities/effects/Missile_C.cpp
    entities/effects/ObjectEffect.cpp
    entities/effects/SimpleScript.cpp
    entities/game-objects/CGameObjectDef.cpp
    entities/game-objects/GameObject.cpp
    entities/game-objects/GameObject_C.cpp
    sound/PlayerSound_C.cpp
    sound/UnitSound_C.cpp
    ui/loot/LootRoll.cpp
    ui/trade/Trade_C.cpp
    world/camera/VehicleCamera_C.cpp
)

target_include_directories(Object
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- ObjectMgrClient

file(GLOB OBJECTMGRCLIENT_SOURCES CONFIGURE_DEPENDS
    "entities/manager/*.cpp"
)
add_library(ObjectMgrClient STATIC
    ${OBJECTMGRCLIENT_SOURCES}
)

target_include_directories(ObjectMgrClient
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- SoundInterface

add_library(SoundInterface STATIC
    sound/SndDebug.cpp
    sound/SoundInterface2.cpp
    sound/SoundInterface2AdvancedKitProperties.cpp
    sound/SoundInterface2Combat.cpp
    sound/SoundInterface2DSP.cpp
    sound/SoundInterface2Emotes.cpp
    sound/SoundInterface2Foley.cpp
    sound/SoundInterface2Footsteps.cpp
    sound/SoundInterface2Glue.cpp
    sound/SoundInterface2Internal.cpp
    sound/SoundInterface2Misc.cpp
    sound/SoundInterface2Reverb.cpp
    sound/SoundInterface2VocalErrorSounds.cpp
    sound/SoundInterface2VoiceChat.cpp
    sound/SoundInterface2Water.cpp
    sound/SoundInterface2ZoneSounds.cpp
    sound/SoundInterface2_CVar.cpp
    sound/SoundInterface2_Scripts.cpp
)

target_include_directories(SoundInterface
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- UIUtil

file(GLOB UIUTIL_SOURCES CONFIGURE_DEPENDS
    "ui/addons/*.cpp"
    "ui/tooltips/*.cpp"
)
add_library(UIUtil STATIC
    ${UIUTIL_SOURCES}
    ui/framework/HealthBar.cpp
    ui/framework/ScriptEvents.cpp
    ui/input/CGCursor_C.cpp
    ui/input/Cursor.cpp
    ui/input/InputControl.cpp
    ui/unit-frames/PortraitButton.cpp
    ui/unit-frames/PortraitButton_Debug.cpp
    ui/world-overlay/SmartScreenRect_Debug.cpp
    ui/world-overlay/SmartScreenRects.cpp
    world/camera/CSimpleCamera.cpp
    world/camera/Camera.cpp
    world/camera/CameraManager.cpp
)

target_include_directories(UIUtil
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- Ui

file(GLOB UI_SOURCES CONFIGURE_DEPENDS
    "ui/abilities/*.cpp"
    "ui/action-bars/*.cpp"
    "ui/calendar/*.cpp"
    "ui/chat/*.cpp"
    "ui/description-text/*.cpp"
    "ui/group/*.cpp"
    "ui/guild/*.cpp"
    "ui/inventory/*.cpp"
    "ui/lcd/*.cpp"
    "ui/macros/*.cpp"
    "ui/model-frames/*.cpp"
    "ui/pvp/*.cpp"
    "ui/quests/*.cpp"
    "ui/support/*.cpp"
)
# The keyboard LCD applets are for Windows; LCD.cpp is for every system.
if (NOT WIN32)
    list(FILTER UI_SOURCES EXCLUDE REGEX "/game/ui/lcd/(EZ_LCD|LCD[A-Z])")
endif ()
add_library(Ui STATIC
    ${UI_SOURCES}
    data/cache/DBItemCache.cpp
    ui/character/AchievementInfo.cpp
    ui/character/BarberShop.cpp
    ui/character/CGPlayerData.cpp
    ui/character/CurrencyTypes.cpp
    ui/character/DanceStudio.cpp
    ui/character/EquipmentManager.cpp
    ui/character/PaperDollInfoFrame.cpp
    ui/character/ReputationInfo.cpp
    ui/character/StableInfo.cpp
    ui/character/USEABLESTYLE.cpp
    ui/framework/FadingScreen.cpp
    ui/framework/GameUI.cpp
    ui/framework/Screen.cpp
    ui/framework/TSGrowableArray.cpp
    ui/framework/VideoOptions.cpp
    ui/framework/WorldFrame.cpp
    ui/framework/WorldFrame_Debug.cpp
    ui/input/KEYBINDING.cpp
    ui/input/MODIFIEDCLICK.cpp
    ui/input/UIBindings.cpp
    ui/loot/LootFrame.cpp
    ui/map/MinimapFrame.cpp
    ui/map/TaxiMapFrame.cpp
    ui/map/WorldMap.cpp
    ui/minigames/CGMinigameInfo.cpp
    ui/social/BattlenetAPI.cpp
    ui/social/BattlenetUI.cpp
    ui/trade/AuctionHouse.cpp
    ui/trade/MailInfo.cpp
    ui/trade/MerchantFrame.cpp
    ui/trade/TradeFrame.cpp
    ui/unit-frames/HealthBar.cpp
    ui/unit-frames/InstanceEncounter_C.cpp
    ui/unit-frames/RuneInfo.cpp
    ui/unit-frames/TotemInfo.cpp
    ui/world-overlay/NamePlateFrame.cpp
)

target_include_directories(Ui
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

if (WIN32)
    target_link_libraries(Ui
        PRIVATE
            lgLcd
    )
endif ()

# ---- WorldClient

file(GLOB WORLDCLIENT_SOURCES CONFIGURE_DEPENDS
    "world/*.cpp"
    "world/buildings/*.cpp"
    "world/doodads/*.cpp"
    "world/map/*.cpp"
    "world/terrain/*.cpp"
    "world/visibility/*.cpp"
    "world/weather/*.cpp"
)
add_library(WorldClient STATIC
    ${WORLDCLIENT_SOURCES}
    world/lighting/DayNightRender.cpp
    world/lighting/DayNight_Debug.cpp
    world/lighting/MapLight.cpp
    world/liquid/LiquidEnvironment.cpp
    world/liquid/LiquidGeomFactories.cpp
    world/liquid/LiquidWaveManager.cpp
    world/liquid/MapChunkLiquid.cpp
    world/liquid/MapWater.cpp
    world/queries/AaBsp.cpp
    world/queries/BspQuery_SegmentLink.cpp
    world/queries/CWorldMath.cpp
    world/queries/MapChunkIntersect.cpp
    world/queries/MapFacet.cpp
    world/queries/MapHeight.cpp
    world/queries/MapIntersect.cpp
    world/queries/MapQuery.cpp
    world/queries/MapTris.cpp
    world/queries/PolyClipper.cpp
    world/shadows/MapShadow.cpp
    world/shadows/ShadowMaps.cpp
    world/shadows/ShadowQuery_CVar.cpp
    world/time/FrameTime.cpp
)

target_include_directories(WorldClient
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# The buildings' own structures use std::span.
target_compile_features(WorldClient PRIVATE cxx_std_20)

# ---- WowServices

file(GLOB WOWSERVICES_SOURCES CONFIGURE_DEPENDS
    "network/login/*.cpp"
)
add_library(WowServices STATIC
    ${WOWSERVICES_SOURCES}
    network/connection/RealmConnection.cpp
    network/connection/TSFixedArray.cpp
    network/connection/WDataStore.cpp
    network/connection/WowConnection.cpp
    network/connection/WowConnectionNet.cpp
    network/download/PatchFiles.cpp
    network/win32/BattlenetLogin.cpp
    network/win32/WowConnection.cpp
    network/win32/WowConnectionNetWin.cpp
    network/win64/BattlenetLogin.cpp
    network/win64/WowConnection.cpp
    network/win64/WowConnectionNetWin.cpp
)

target_include_directories(WowServices
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- WowSvcs

file(GLOB WOWSVCS_SOURCES CONFIGURE_DEPENDS
    "network/client-services/*.cpp"
    "network/warden/*.cpp"
)
add_library(WowSvcs STATIC
    ${WOWSVCS_SOURCES}
    network/download/FileDownload.cpp
    network/download/HttpDownload.cpp
    ui/social/FriendList.cpp
)

target_include_directories(WowSvcs
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ---- WowClientMain and Wow

# The client's objects are compiled once and linked into Wow and WowClient. They are linked in the order of this list:
# keep it. GameCallback.cpp, in the same folder, belongs to Game.
if (WOWDECOMP_ARCH_64)
    file(GLOB PLATFORM_SOURCES CONFIGURE_DEPENDS "app/win64/*.cpp")
else ()
    file(GLOB PLATFORM_SOURCES CONFIGURE_DEPENDS "app/win32/*.cpp")
endif ()
add_library(WowClientMain OBJECT
    app/Client.cpp
    app/ClientCommands.cpp
    app/Client_Debug.cpp
    app/Hardware.cpp
    app/LoadingScreen.cpp
    app/WowSysMessageOutput.cpp
    ${PLATFORM_SOURCES}
)

add_executable(Wow WIN32)

if (WOWDECOMP_ARCH_64)
    set(WOW_OUTPUT_NAME Wow64)
else ()
    set(WOW_OUTPUT_NAME Wow32)
endif ()

set_target_properties(Wow PROPERTIES
    OUTPUT_NAME ${WOW_OUTPUT_NAME}
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/Win
)

foreach (config ${CMAKE_CONFIGURATION_TYPES} ${CMAKE_BUILD_TYPE})
    string(TOUPPER ${config} config)
    set_target_properties(Wow PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config} ${CMAKE_SOURCE_DIR}/bin/Win)
endforeach ()

target_link_options(Wow PRIVATE "-Wl,--entry=start" "-Wl,-Map=$<TARGET_FILE_DIR:Wow>/$<TARGET_FILE_BASE_NAME:Wow>.map")

# The engine and client libraries the client objects use; Wow and WowClient get them through WowClientMain.
target_link_libraries(WowClientMain
    PUBLIC
        BLPFile
        Base
        BlizzardCore
        ComSat
        ConsoleBase
        Event
        FFX
        Frame
        FrameScript
        lua
        FrameXML
        Gx
        Gxu
        Images
        Model2
        Os
        Scrn
        Services
        ShaderEffect
        Tempest
        SoundEngine
        SteelseriesMouse
        Storm
        WoWCommon
        Battlenet
        Console
        ConsoleDevice
        DB
        Game
        Glue
        LiquidSystem
        Magic
        Minigame
        Net
        Object
        ObjectAlloc
        ObjectMgrClient
        Ecs
        Extensions
        SoundInterface
        UIUtil
        Ui
        WorldClient
        WowServices
        WowSvcs
)

target_link_libraries(Wow
    PRIVATE
        WowClientMain
)
