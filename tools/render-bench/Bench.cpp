#include <windows.h>
#include <dbghelp.h>
#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "engine/base/Base.h"
#include "engine/console/ConsoleCommand.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/event/Event.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/graphics/device/BendingRenderer.h"
#include "engine/graphics/device/BuildingRenderer.h"
#include "engine/graphics/device/ScreenFogRenderer.h"
#include "engine/graphics/device/EdgeSmoothingRenderer.h"
#include "engine/graphics/device/GrassRenderer.h"
#include "engine/graphics/device/ScreenPassRenderer.h"
#include "engine/graphics/device/ModelRenderer.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/ModelFileParticles.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/util/GxuLight.h"
#include "engine/platform/OsIME.h"
#include "engine/platform/System.h"
#include "engine/platform/Time.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "engine/math/crandom.h"
#include "engine/models/ModelGroups.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/app/Client.h"
#include "game/app/console/ConsoleDevice.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/Startup_StringsRec.h"
#include "game/entities/units/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/world/World.h"
#include "game/world/buildings/BuildingDraw.h"
#include "game/world/WorldParam.h"
#include "game/world/lighting/PlayerLamp.h"
#include "game/world/shadows/shadow.h"
#include "game/world/terrain/GrassDraw.h"
#include "game/world/terrain/GroundDraw.h"
#include "game/app/WowSysMessageOutput.h"
#include "tools/render-bench/Buildings.h"
#include "tools/render-bench/ModelBatches.h"
#include "tools/render-bench/ModelHits.h"
#include "tools/render-bench/ModelLoads.h"
#include "tools/render-bench/ModelPoses.h"
#include "tools/render-bench/Models.h"
#include "tools/render-bench/Chunks.h"
#include "tools/render-bench/Terrain.h"
#include "tools/render-bench/Clock.h"
#include "tools/render-bench/Device.h"
#include "tools/render-bench/Groups.h"
#include "tools/render-bench/Materials.h"
#include "tools/render-bench/Entities.h"
#include "tools/render-bench/Formula.h"
#include "tools/render-bench/Image.h"
#include "tools/render-bench/Particles.h"
#include "tools/render-bench/Queries.h"
#include "tools/render-bench/Light.h"
#include "tools/render-bench/Tables.h"
#include "tools/render-bench/Shadows.h"
#include "tools/render-bench/Startup.h"
#include "tools/render-bench/Textures.h"
#include "tools/render-bench/World.h"

/**
 * RenderBench: draws scenes of the game world with no server nor login, saves a picture of each and measures its
 * frames. See USAGE.
 *
 * Each scene goes through these steps, a frame of the screen layer at a time:
 *   load      the world's time stands still, and the frames go on until no file is asked for any more
 *   place     the creatures are put on the ground, and what they ask for is loaded too
 *   warm-up   a fixed number of frames of 1/60 s, for the fades, the light and the particles to settle: the picture then
 *             shows the same moment in every run
 *   picture   the last frame of the warm-up, read back before its present
 *   measure   the frames timed, the world still moving 1/60 s a frame whatever they take, for every run to draw
 *             the same thing
 */

static const char USAGE[] =
    "RenderBench64 -data <Data folder> [options]\n"
    "  -size <W>x<H>      window size, larger than the monitor too (default 1600x900)\n"
    "  -run <folder>      where the engine writes its WTF and Logs folders (default: the current folder)\n"
    "  -out <folder>      where the pictures and results-Vulkan.csv go (default: the run folder)\n"
    "  -scenes <file>     the scenes, one a line; default: the built-in list\n"
    "  -only <name>       draws only this scene of the list; can be repeated\n"
    "  -creatures <count> creatures in each block of the scenes, in place of the block's own number\n"
    "  -frames <count>    frames measured for each scene (default 300)\n"
    "  -warmup <count>    frames of 1/60 s before the picture (default 240)\n"
    "  -move <f>,<l>,<u>,<t>  moves the camera from the warm-up on: yards a second forward, left and up of where it looks at\n"
    "                     first, and degrees a second to the left. It goes for 3 s, comes back, and starts again\n"
    "  -pictures <count>  that many pictures of each scene, 10 frames apart, the last at the end of the warm-up\n"
    "  -still 1           the time of the world stands still from the first of these pictures on: with -move they differ by the\n"
    "                     place of the camera alone\n"
    "  -limit <seconds>   gives up when a scene takes longer (default 180)\n"
    "  -restart <W>x<H>   changes the window's size with gxRestart, halfway through the first warm-up: the pictures then\n"
    "                     compare with those of a run that starts at that size\n"
    "  -cvar <name=value> any setting of the client; can be repeated\n"
    "  -turn <name=value> changes a setting halfway through the frames measured, and prints how long the frames after take;\n"
    "                     can be repeated, for changes at once: the last may be gxRestart=\n"
    "  -turn-pictures <count> a picture of each of that many frames from the change on, <scene>-turn-<n>\n"
    "  -early <name=value> the same halfway through each warm-up, before the picture. Of both, a name that starts with WOW_\n"
    "                     is a variable of the environment\n"
    "  -formula <draws>   no scene: compares the first world program of our own with the game's, on pictures of the same\n"
    "                     objects, then times both, on that many small objects and on a few large ones\n"
    "  -layers <tile>     needs -terrain: prints the textures of the layers of each chunk of the tiles whose name holds\n"
    "                     that text, given in small letters\n"
    "  -sizes <building>  places the building at size 1, 2 and 0.5 over each scene and compares what the world answers of it\n"
    "  -ground <yards>    checks the ground around the camera of each scene against the heights of its files\n"
    "  -chunks <mode>     listens to the chunks of ground the world makes and frees, and checks all it is told against the\n"
    "                     files: 1 from the start, 2 coming late, leaving and coming back; 3 prints the time of a notice,\n"
    "                     4 keeps the squares of every chunk, for the time of a load and the memory, 5 makes and checks the\n"
    "                     squares of every tile of the map of each scene\n"
    "  -player <x>,<y>,<z>,<facing>  where the feet of a character stand, in the world and in degrees: its light is drawn, not\n"
    "                     the character\n"
    "  -bearer 1          the first creature of each scene stands for the character: it is not lit by that light; 2: it is\n"
    "  -fly <x>,<y>       with -chunks 1, 2 or 4: once a scene is loaded, the camera flies that many yards along the\n"
    "                     world's x and y\n"
    "  -queries <count>   asks the world that many points around the camera of each scene, once it is loaded, and writes\n"
    "                     the answers to <scene>-queries.txt: two builds that answer the same write the same bytes\n"
    "  -hits <count>      after the picture of each scene, points at its models that many times as the mouse does, and\n"
    "                     writes what it finds to <scene>-hits.txt, which compares in the same way\n"
    "  -seen 1            after the picture of each scene, writes the models it drew to <scene>-seen.txt, with their places,\n"
    "                     and prints the light and the fog of the place\n"
    "  -shadows 1         compares what the game's program and ours draw in the shadow of the maps of each scene, in place of\n"
    "                     its pictures; fails when no scene has a shadow outside, or none inside: the scenes\n"
    "                     of shadow-scenes.txt, next to the sources, have both at every quality\n"
    "  -textures 1        no scene: loads texture files made for it in the run folder, larger than what the client reads at a\n"
    "                     time, or damaged, and looks at them on the screen\n"
    "  -textures 2        reads every texture of the archives, draws nothing and prints the counts and the refusals\n"
    "  -particles 1       no scene: compares the quads our program makes of emitters of every kind with the vertices of the\n"
    "                     game, then pictures of them with those of its programs\n"
    "  -particles 2       compares the quads of all the emitters of each scene, after its picture\n"
    "  -plain <n>         each n-th emitter of the scenes has one colour in place of its texture\n"
    "  -device 1          no scene: small drawings with one right answer for the depth bias, the buffers of a model and the\n"
    "                     occlusion queries\n"
    "  -tables 1          no scene: prints what the client holds of the tables it reads as rows, from which files, and\n"
    "                     writes those files under <out>\\tables\n"
    "  -light-places <maps>  no scene: the light of ten places of each map at four hours, beside a second rule, written to\n"
    "                     light-places.txt. The maps are numbers or names of folders, with commas between them\n"
    "  -light-frames <map>  no scene: the light of the frame at every light of the map, as the world updates it, read\n"
    "                     from the state it publishes and checked; written to light-frames.txt\n"
    "  -light-less <table>  with -light-frames: LightParams, LightData or LightSkybox is first loaded again without\n"
    "                     its newer file; <table>:refused loads it with a layout number its reader refuses\n"
    "  -light <count>     no scene: asks the day and night code for the light of that many places, times and weathers of\n"
    "                     the maps of the light table, and writes the answers to light-answers.txt\n"
    "  -materials 1       no scene: the materials our programs draw some models of the game with, as their textures change\n"
    "  -model-loads <list>  no scene: loads the models of the list at once as the client does, and says how long it takes; then\n"
    "                     the cases of the life of a file, and damaged copies in the run folder. The list is a file with\n"
    "                     the name of a model at the end of each line, or a number: each n-th model of the archives\n"
    "  -model-loads-end <list>  only asks for them, and ends while they load\n"
    "  -model-poses <n>   no scene: each n-th model of the archives plays its sequences; hashes of its bones, its lights, its events\n"
    "                     and all that is asked of it are written to model-poses.txt, to compare two builds\n"
    "  -groups <n>        no scene: each n-th model of the archives, three copies drawn in groups, compared with the same drawn one by\n"
    "                     one by the programs of the game; needs the debug features\n"
    "  -decals 1          circles of selected units and footprints on the ground ahead of the camera of each scene\n"
    "  -players-buildings 0  the programs of the newer client never draw the newer buildings\n"
    "  -players-models 0  nor the newer models; 2: they are taken and every draw of theirs fails, as without memory\n"
    "  -players-particles 0  nor the particles of the newer models\n"
    "  -fade <share>      every model of the world is faded to this share, 0 to 1\n"
    "  -fade-far <share>  every model of the maps is faded to this share as by its distance: its particles too\n"
    "  -own-ground 1      our own programs draw the ground of the newer maps, whatever files of the newer client there are\n"
    "  A scene: name map x y z yaw pitch time [weather=rain|snow|sand] [effect=<ID of ScreenEffect.dbc>]\n"
    "           [view=<left>,<right>,<bottom>,<top>]\n"
    "    map: its ID or its folder's name; yaw: degrees from north to west; pitch: degrees up; time: HH:MM\n"
    "    view: the part of the window the world is drawn in, 0 to 1; without it, all of it\n"
    "    # starts a comment\n"
    "  The creatures of a scene, on the lines after it:\n"
    "    + display x y z facing scale animation phase [weapon]\n"
    "      one creature. display: CreatureDisplayInfo.dbc; z: about the ground, found within 2.5 yards; facing: as yaw;\n"
    "      animation: AnimationData.dbc; phase: milliseconds into it; weapon: ItemDisplayInfo.dbc\n"
    "    * count x y z facing spacing columns scale display[:weapon] ...\n"
    "      a block of them. x y z: the middle of its first row, the next ones behind it; the displays, then four\n"
    "      animations (stand, run, walk, ready) and the phases, take turns\n"
    "RenderBench64 -data <Data folder> -terrain <seconds> [-run <folder>]\n"
    "  reads every map, tile and low detail of the archives with the client's readers and prints the counts and the\n"
    "  refusals, then reads damaged copies of them for that many seconds; draws nothing. Exit code 4 when a file was\n"
    "  refused or has a chunk no reader knows\n"
    "RenderBench64 -data <Data folder> -models <seconds> [-model-kinds 1|2|3] [-run <folder>]\n"
    "  reads every model of the archives with its skins, skeleton and keys into the client's own structures and writes\n"
    "  a number for each to model-reads.txt, to compare two builds, then reads damaged copies for that many seconds; draws\n"
    "  nothing. -model-kinds: 1 the stock models, 2 the newer ones, 3 both; with 8 added, every model\n"
    "  is read again by all the threads of the processor at once; with 4 added, the files\n"
    "  kept for the damaged copies are written to the run folder. Exit code 4 for an unknown chunk\n"
    "  or an unsafe copy\n"
    "RenderBench64 -data <Data folder> -model-batches 1|2|3|6 [-run <folder>]\n"
    "  writes a number for what the batches of each skin are drawn with to model-batches.txt, to compare two builds.\n"
    "  1: the stock models; 2: the newer ones, and counts what their batches ask for; 3: both; 6: 2 and the\n"
    "  effects of each model. Exit code 4 for a refused file\n"
    "RenderBench64 -data <Data folder> -buildings <seconds> [-run <folder>]\n"
    "  reads every building of the archives with the client's readers and prints the counts and the refusals, then\n"
    "  reads damaged copies of them for that many seconds; draws nothing. Exit code 4 when a file was refused\n"
    "RenderBench64 -data <Data folder> -building <file.wmo> [-building ...] [options]\n"
    "  draws each building alone, from outside, the camera placed from its bounds, in place of the scenes; a picture\n"
    "  of each as for a scene. With -queries <count>, that many lines through its groups are compared with a slow\n"
    "  reference that tests every face. -building-liquid <file.wmo> draws it from inside its first liquid.\n"
    "  A build with the debug features draws every group, else those seen from outside\n"
    "  After the file, with no space: ,inside puts the camera in the largest group lit as inside, ,group=<n> in that one;\n"
    "  ,time=<HH:MM>, ,yaw=<degrees> and ,pitch=<degrees> as for a scene; ,near=<times> the usual distance;\n"
    "  ,eye=<x>:<y>:<z> puts the camera there from the origin of the building, looking along yaw and pitch;\n"
    "  ,at=<map>:<x>:<y>:<z> puts the building there, with the fog of the place; ,name=<name> of its picture\n"
    "  ,creature=<display>:<forward>:<left> puts a creature on the floor there, in yards from the camera, turned to it;\n"
    "  can be repeated\n"
    "  -building-list <file>: more of them, one a line\n"
    "  -old-buildings 1: the newer buildings are drawn with the client's own programs, to compare\n"
    "  -occlusion 0: nothing is left out because the ground or a hidden wall stands in front of it\n"
    "  -portals 0: the groups are drawn whatever the portals between them say; needs the debug features\n"
    "  -memory 1: prints the memory in use before each building is opened, and once the last is closed\n"
    "  -first-sight 1: prints the longest frame of each building up to its picture, without the wait for the files and the\n"
    "  first frame, which opens the map, and how long the draws of the world waited for pipelines in the worst frame\n"
    "  -unready 1: takes the pictures even while surfaces are drawn plainer or left out, as with programs that are not made yet.\n"
    "  Without it a picture waits for them, 30 s at most, then the scene fails\n"
    "RenderBench64 -compare <a.bmp> <b.bmp> [<difference.bmp>] [-threshold <0 to 255>]\n"
    "  prints the mean absolute difference (0 to 255) and the share of the pixels over the threshold (default 8);\n"
    "  the difference picture is 8 times brighter than the difference\n"
    "Exit code: 0 done, 1 bad arguments or files, 2 the device or the data does not start, 3 time limit, 4 a scene\n"
    "failed.\n";

/** In the names of the files and in the results, to compare them with those of another renderer. */
static const char DEVICE_NAME[] = "Vulkan";

static const char* const DEFAULT_SCENES[] = {
    "dalaran        571   5700    620   690    10   -10  18:00", // a capital city: many models and buildings
    "elwynn         0    -9440    -60    85  -110   -12  09:00", // open land, trees and a river
    "ironforge      0    -4960   -930   510   -45    -5  12:00", // inside a building
    "stormpeaks     571   6130  -1060   440    60    -8  12:00", // snow
    "zangarmarsh    530    300   6200    60     0   -10  15:00", // liquids and glowing plants
    "crowd          1    -2350   -500     5     0   -12  12:00", // creatures on open land: behind the camera, a building and a hill too
    "  * 51 -2325 -500 -9 180 5 10 1 175:679 26 188 415:782 165 1070 525 387 1126 158:862 707 1130 915 322 336 10811 179",
    "  * 12 -2240 -500 -9 170 9 6 1.5 1126 415:782 179 387 1070 158:862",
    "  * 6 -2362 -500 -9 0 4 3 1 175:679 1070 707 26 165 525",
    "  * 6 -2300 -452 -9 180 4 3 1 415:782 1070 158:862",
    "  * 8 -2060 -610 40 180 5 4 1 175:679 1070 707 1130",
    "crowd-inside   0    -9468     28  59.5   -90    -5  12:00", // seen from inside: in the room, behind a doorway, behind the camera, upstairs, outside
    "  * 6 -9468.5 21.5 56 90 1.8 3 0.7 26 188 10811 175:679 158:862 165",
    "  + 1070 -9466.5 15 57.5 90 0.6 0 300",
    "  + 387 -9464.5 14 57.5 60 0.8 5 900",
    "  + 158 -9467 4 57.5 90 0.9 25 500 862",
    "  + 1130 -9467.5 0 57.5 90 0.5 0 1500",
    "  * 2 -9468 33 57 -90 2 2 0.8 175:679 158:862",
    "  * 3 -9460 42 57.5 90 2 1 0.8 415:782 1070 158:862",
    "  * 3 -9463 22 64.5 -90 2 3 0.8 26 188 10811",
    "  * 4 -9455 60 57 -90 3 2 1 175:679 1070 165 158:862",
    "crowd-door     0    -9458     54  59.5   -98    -3  12:00", // seen from outside: in front, behind the door, further inside, upstairs, behind the camera
    "  * 3 -9460 42 57.5 90 2 1 0.8 175:679 1070 158:862",
    "  * 6 -9468.5 21.5 56 90 1.8 3 0.7 26 188 10811 175:679 158:862 165",
    "  * 3 -9463 22 64.5 -90 2 3 0.8 26 188 10811",
    "  * 4 -9464 48 57 90 2 4 1 188 175:679 1070 165",
    "  * 2 -9458 60 57 -90 3 2 1 707 26",
    "fight          1    -2350   -500    12     0   -18  12:00", // the cost of a creature, with -creatures
    "  * 100 -2310 -500 -9 180 3 20 1 175:679 26 188 415:782 165 1070 525 387 1126 158:862 707 1130 915 322 336 10811 179",
    "snowstorm      571   6130  -1060   440    60    -8  12:00 weather=snow",
    "sandstorm      1    -7600  -2900    20    30    -5  12:00 weather=sand", // points smaller than a pixel
    "rainstorm      0    -9440    -60    85  -110   -12  09:00 weather=rain",
    "death          0    -9440    -60    85  -110   -12  09:00 effect=1", // the full screen passes other than the glow
    "invisible      0    -9440    -60    85  -110   -12  09:00 effect=81",
    "view           0    -9440    -60    85  -110   -12  09:00 weather=snow view=0.2003,0.7001,0.2503,0.8001", // clipping
};

enum EXIT_CODE {
    EXIT_DONE = 0,
    EXIT_ARGUMENTS = 1,
    EXIT_START = 2,
    EXIT_TIME_LIMIT = 3,
    EXIT_SCENE = 4,
};

static const int32_t NOT_INSIDE = -2;

struct Scene {
    /// Its place in the whole list, from 1.
    uint32_t number;
    std::string name;
    std::string map;
    float position[3];
    float yaw;
    float pitch;
    int32_t timeOfDay;
    /// With a building, x and y are yards forward and to the left of the camera until it is opened.
    std::vector<Creature> creatures;
    WorldLook look;
    /// A building drawn alone: the place and the angles are then set from its bounds when it is opened.
    std::string building;
    /// The camera is put in the first liquid of the building, in place of outside it.
    bool insideLiquid = false;
    /// The camera is put in this group of the building; -1: in the largest inside, NOT_INSIDE: outside it.
    int32_t insideGroup = NOT_INSIDE;
    /// The yaw is given, so that it is not the one of the place inside.
    bool yawGiven = false;
    /// The building is part of the map around it.
    bool withFog = false;
    /// Times the usual distance from a building.
    float distance = 1.0f;
    /// Where the camera is from the origin of the building, when it is given.
    bool hasEye = false;
    float eye[3] = {};
};

struct Options {
    std::string data;
    std::string size = "1600x900";
    std::string restart;
    /// Settings to change while frames are measured, as commands of the console.
    std::vector<std::string> turns;
    std::vector<std::string> earlyTurns;
    std::string run = ".";
    std::string out;
    std::string scenes;
    std::vector<std::string> only;
    std::vector<std::string> cvars;
    /// 0: the number of each block.
    uint32_t creatures = 0;
    uint32_t frames = 300;
    uint32_t warmup = 240;
    uint32_t limit = 180;
    uint32_t pictures = 1;
    /// Objects of the timed scene of -formula; 0: the scenes are drawn instead.
    uint32_t formula = 0;
    /// In place of the scenes: 1 for the textures made for the test, 2 for those of the archives (Textures.h).
    int32_t textures = 0;
    /// 1 for emitters made for the test in place of the scenes, 2 for those of the scenes (Particles.h).
    int32_t particles = 0;
    /// Each how many'th emitter of the scenes has one colour in place of its texture (Particles.h); 0 for none.
    uint32_t plain = 0;
    /// In place of the scenes: the small drawings of Device.h.
    int32_t device = 0;
    /// In place of the scenes: that many questions to the light of the day and night code (Light.h).
    uint32_t light = 0;
    /// In place of the scenes: the light of ten places of each of these maps (Light.h).
    std::string lightPlaces;
    /// In place of the scenes: the light of the frame at every light of this map, and the table it is asked without (Light.h).
    std::string lightFrames;
    std::string lightLess;
    /// In place of the scenes: what the client holds of the tables it reads as rows (Tables.h).
    bool tables = false;
    /// In place of the scenes: the checks of Materials.h.
    int32_t materials = 0;
    /// In place of the scenes: loads the models of this list (ModelLoads.h); empty for none.
    std::string modelLoads;
    bool modelLoadsEnd = false;
    /// In place of the scenes: plays one of so many models (ModelPoses.h); 0 for none.
    uint32_t modelPoses = 0;
    /// In place of the scenes: draws one of so many models (Groups.h); 0 for none.
    uint32_t groups = 0;
    /// Points asked around the camera of each scene; 0 for none.
    uint32_t queries = 0;
    uint32_t hits = 0;
    /// Writes the models of each picture: ModelSeenWrite.
    bool seen = false;
    /// Yards around the camera of each scene where the ground is checked against the heights of its files; 0 for none.
    float ground = 0.0f;
    /// A listener of the chunks of ground (Chunks.h); 0 for none.
    int32_t chunks = 0;
    /// How far the camera flies once a scene is loaded, with chunks, along the world's x and y.
    bool hasFly = false;
    float fly[2] = {};
    /// A building placed at size 1 and 2 over each scene, to compare what the world answers about it; empty for none.
    std::string sizes;
    /// Part of the name of the tiles whose layers the check of the terrain prints; empty for none.
    std::string layers;
    /// In place of the pictures of the scenes: their shadow maps, read by both programs (Shadows.h).
    int32_t shadows = 0;
    /// Reads the buildings in place of drawing; seconds of damaged copies.
    int32_t buildings = -1;
    /// Reads the ground in place of drawing; seconds of damaged copies.
    int32_t terrain = -1;
    /// Reads the models in place of drawing; seconds of damaged copies, and which versions (Models.h).
    int32_t models = -1;
    uint32_t modelKinds = 3;
    /// Follows what the models are drawn with in place of drawing (ModelBatches.h): which versions; 0 for none.
    uint32_t modelBatches = 0;
    /// How many frames from the change of -turn on have their picture kept.
    uint32_t turnPictures = 0;
    /// Buildings drawn alone, in place of the scenes.
    std::vector<std::string> building;
    /// Buildings drawn alone from inside their first liquid.
    std::vector<std::string> buildingLiquid;
    int32_t oldBuildings = 0;
    int32_t portals = 1;
    bool occlusion = true;
    int32_t memory = 0;
    int32_t firstSight = 0;
    int32_t unready = 0;
    /// Circles and footprints on the ground of each scene.
    int32_t decals = 0;
    bool ownGround = false;
    bool playersBuildings = true;
    int32_t playersModels = 1;
    bool playersParticles = true;
    /// The alpha every model of the world is given.
    float fade = 1.0f;
    /// The same for the models of the maps, by the fade of their distance.
    float fadeFar = 1.0f;
    /// Yards a second forward, left and up, degrees a second to the left.
    float move[4] = {};
    /// The time of the world stands still from the first picture of a scene on.
    bool still = false;
};

enum STEP {
    STEP_OPEN,
    STEP_LOAD,
    STEP_WARM_UP,
    STEP_MEASURE,
    STEP_DONE,
};

struct Frame {
    double total; // from the end of the present before to the end of this one's
    double present;
    double sleep; // of the event loop, which gives no more than a frame a millisecond
    uint32_t draws;
    uint32_t primitives;
    double gpu; // of the frame the GPU ended meanwhile, 0 when the device does not count it
    double pipelines; // the wait of the draws of the world for theirs, as above
    EntityCounts entities;
    ModelFilePrograms::Counts models; // of the newer models
    GrassDraw::Counts grass;
};

static Options s_options;
static std::vector<Scene> s_scenes;
static int s_exitCode;

static HEVENTCONTEXT s_context;
static HLAYER s_layer;
static FILE* s_results;

static STEP s_step;
static size_t s_scene;
static uint32_t s_stepFrames;
static uint32_t s_idleFrames;
static bool s_placed;
static bool s_redrawn;
static double s_sceneStart;
static double s_loadSeconds;
static double s_lastPresentEnd;
/** Since the end of the last present. */
static double s_slept;
static const DWORD s_mainThread = GetCurrentThreadId();
static bool s_takePicture;
/** The frame of the picture is drawn again, its time standing still, until all of it is what it should be. */
static bool s_held;
/** Before the frame of the picture. */
static WorldClouds s_clouds;
/** Of the last frame, and since when there are some; 0 for none. */
static UnreadyDraws s_unready;
/** What the programs of the player's files drew of the buildings, in the last frame. */
static BuildingCounts s_buildings;
/** What the passes over the screen took and drew, in the last frame. */
static ScreenPassUse s_passes;
/** What the lit fog took and drew, in the last frame. */
static ScreenFogUse s_fog;
/** What the smoothing of the edges took, in the last frame. */
static EdgeSmoothingUse s_smoothing;

/// The newer models of the last frame: the draws of its three passes, and when the count of those that wait last changed.
static ModelFilePrograms::Counts s_models;
/// The particles of the newer models of the last frame.
static ModelFileParticles::Counts s_particles;
static uint32_t s_modelsLate;
static double s_modelsSince;
static double s_unreadyStart;
/** How many chunks the renderer of the ground gave back in the last frame, and since when it is as many. */
static uint32_t s_groundLeft;
static double s_groundSince;
/** Frames since the camera started to move. */
static uint32_t s_moveFrames;
static std::vector<Frame> s_frames;
/** When the frame started to draw, and the longest of the scene so far (-first-sight). */
static double s_drawStart;
static double s_longestFrame;
static uint32_t s_longestFrameNumber;
static uint32_t s_sightFrames;
/** The start of the first frame of the scene, and the end of the first one the programs of the newer client drew walls in, and all they can. */
static double s_sightStart;
static double s_firstWalls;
static double s_allWalls;
static uint32_t s_longestPipelineWait;
static uint32_t s_pipelineWaits;
static uint32_t s_plainerFrames;
/** The frames that left surfaces out, and from the first to the last of them. */
static uint32_t s_missingFrames;
static double s_missingStart;
static double s_missingSeconds;
/** Set while frames are measured, for a profiler outside: "RenderBench.Measure.<process id>". */
static HANDLE s_measureEvent;

static const float DEGREE = 3.14159265f / 180.0f;
/// How high above a floor the camera is, in yards.
static const float EYES = 1.8f;
/** How far the camera of a building drawn alone is from its middle, in times the half of its diagonal. */
static const float BUILDING_DISTANCE = 2.0f;
/** How far from the camera the world still sorts a group of a building to draw it, in yards, with a margin. */
static const float BUILDING_SORT_REACH = 2100.0f;
static const float FRAME_SEC = 1.0f / 60.0f;
/** Frames in a row with no file asked for, after which a scene is loaded. */
static const uint32_t LOADED_IDLE_FRAMES = 30;
/**
 * The row the clouds go on from once a scene is loaded. Any would do; creatures took a frame more to load when the pictures others are
 * compared with were made, and with these two rows they stay the same.
 */
static const uint32_t CLOUD_ROW = 88;
static const uint32_t CLOUD_ROW_CREATURES = 96;
/** How long a picture waits for what is not ready. */
static const double UNREADY_SEC = 30.0;
/** Between two pictures of a scene (-pictures). */
static const uint32_t PICTURE_FRAMES = 10;
/** The camera goes that long before it comes back (-move). */
static const float MOVE_SEC = 3.0f;

// ---- Time limit

static std::atomic<uint64_t> s_deadline;

static void SetDeadline() {
    s_deadline = GetTickCount64() + static_cast<uint64_t>(s_options.limit) * 1000;
}

/** Ends the process, whatever the main thread is stuck in. */
static DWORD WINAPI WatchDeadline(LPVOID parameter) {
    while (GetTickCount64() < s_deadline) {
        Sleep(200);
    }

    printf("time limit of %u s reached%s%s\n", s_options.limit, s_scene < s_scenes.size() ? " in " : "", s_scene < s_scenes.size() ? s_scenes[s_scene].name.c_str() : "");
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), EXIT_TIME_LIMIT);
    return 0;
}

// ---- Results

/** The last picture of a scene has its name alone, those before it their number too (-pictures). */
static std::string PicturePath(const Scene& scene, uint32_t left, uint32_t turn) {
    const std::string number = turn ? "-turn-" + std::to_string(turn) : left ? "-" + std::to_string(s_options.pictures - left) : "";
    return s_options.out + "\\" + scene.name + number + "-" + DEVICE_NAME + ".bmp";
}

/** The picture of the frame; with a number from 1, one of the frames from the change of -turn on. */
static void TakePicture(const Scene& scene, uint32_t turn = 0) {
    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);
    CiRect rect;
    rect.minX = 0;
    rect.minY = 0;
    rect.maxX = static_cast<int32_t>(window.maxX - window.minX);
    rect.maxY = static_cast<int32_t>(window.maxY - window.minY);
    TSGrowableArray<CImVector> pixels;
    GxReadPixels(rect, pixels);

    Image image;
    image.width = static_cast<uint32_t>(rect.maxX - rect.minX);
    image.height = static_cast<uint32_t>(rect.maxY - rect.minY);

    if (pixels.Count() != image.width * image.height || !pixels.Count()) {
        printf("%s: the device gave no picture\n", scene.name.c_str());
        s_exitCode = EXIT_SCENE;
        return;
    }

    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(pixels.Ptr());
    image.pixels.assign(bytes, bytes + static_cast<size_t>(pixels.Count()) * 4);
    const std::string path = PicturePath(scene, (s_options.warmup - s_stepFrames) / PICTURE_FRAMES, turn);

    if (!ImageWriteBmp(path.c_str(), image)) {
        printf("%s: could not write %s\n", scene.name.c_str(), path.c_str());
        s_exitCode = EXIT_SCENE;
    }
}

static void WriteResults(const Scene& scene) {
    std::vector<double> totals;
    double total = 0.0;
    double present = 0.0;
    double sleep = 0.0;
    double draws = 0.0;
    double primitives = 0.0;
    double gpu = 0.0;
    double drawn = 0.0;
    double culled = 0.0;
    double unseen = 0.0;

    for (const Frame& frame : s_frames) {
        totals.push_back(frame.total * 1000.0);
        total += frame.total * 1000.0;
        present += frame.present * 1000.0;
        sleep += frame.sleep * 1000.0;
        draws += frame.draws;
        primitives += frame.primitives;
        gpu += frame.gpu * 1000.0;
        drawn += frame.entities.drawn;
        culled += frame.entities.culled;
        unseen += frame.entities.unseen;
    }

    if (totals.empty()) {
        return;
    }

    std::sort(totals.begin(), totals.end());
    const double count = static_cast<double>(totals.size());
    const double median = totals[totals.size() / 2];
    const double slowest = totals[std::min(totals.size() - 1, static_cast<size_t>(std::ceil(count * 0.99)) - 1)];

    printf("%-14s average %7.3f ms, median %7.3f, 99%% %7.3f; main thread %7.3f, present %7.3f, sleep %7.3f; GPU %7.3f; %5.0f draws, %8.0f primitives; loaded in %.1f s",
        scene.name.c_str(), total / count, median, slowest, (total - present - sleep) / count, present / count, sleep / count, gpu / count, draws / count, primitives / count, s_loadSeconds);

    printf("; longest frame %.3f", totals.back());

    if (!scene.creatures.empty()) {
        printf("; %zu creatures: %.1f drawn, %.1f culled, %.1f not reached", scene.creatures.size(), drawn / count, culled / count, unseen / count);
    }

    // Of the last frame.
    if (const ModelGroups::Counts& groups = ModelGroups::LastCounts(); groups.elements || groups.left) {
        printf("; %u batches of models in %u groups, %u of one, %u of these of joined parts; %u batches left to the game's programs", groups.elements, groups.groups, groups.alone, groups.joined, groups.left);
    }

    if (s_unready.withoutProgram) {
        printf("; %u batches of models that no program draws", s_unready.withoutProgram);
    }

    // Of the last frame too.
    if (const GroundDraw::Counts& ground = GroundDraw::LastView(); ground.visible) {
        printf("; ground: %u chunks in view, %u drawn from the card, %u given back, %u for the older drawing", ground.visible, ground.drawn, ground.left, ground.others);

        if (ground.farSquares) {
            printf(", %u with %u squares of the far ground in their place, from %u tiles", ground.replaced, ground.farSquares, ground.farTiles);
        }

#ifdef WOWDECOMP_DEBUG_FEATURES
        printf(", %u faults so far", GroundDraw::Faults());
#endif
    }

    if (s_models.draws || s_models.left || s_models.late) {
        printf("; models: %u draws by the player's programs for %u batches, %u batches left, %u models wait, %llu bytes written", s_models.draws, s_models.elements, s_models.left, s_models.late,
            static_cast<unsigned long long>(g_theGxDevicePtr->Models() ? g_theGxDevicePtr->Models()->Counts().bytes : 0));
    }

    if (std::ranges::any_of(s_frames, [](const Frame& frame) { return frame.models.decals != 0; })) {
        const auto [fewest, most] = std::ranges::minmax(s_frames, {}, [](const Frame& frame) { return frame.models.decals; });
        printf("; %u to %u sheets a frame laid on what is behind them", fewest.models.decals, most.models.decals);
    }

    if (s_particles.emitters || s_particles.withoutQuads) {
        printf("; particles: %u emitters of the newer models, %u drawn by the player's programs with %u particles, %u lit by a room, %u wait, %u without programs, %u without a texture, %u of another blend, %u with neither a head nor a tail, %u that bend with %u of these drawn in %.1f MB", s_particles.emitters, s_particles.drawn,
            s_particles.particles, s_particles.roomLit, s_particles.late, s_particles.refused, s_particles.noTexture, s_particles.otherBlend, s_particles.withoutQuads, s_particles.bends, s_particles.bent,
            static_cast<double>(g_theGxDevicePtr->Bending() ? g_theGxDevicePtr->Bending()->Bytes() : 0) / (1024.0 * 1024.0));
    }

    if (s_buildings.drawn || s_buildings.loading || s_buildings.refused || s_buildings.notReady) {
        printf("; buildings: %u batches by the player's programs, %u whose programs are not ready, %u refused, %u not ready", s_buildings.drawn, s_buildings.loading, s_buildings.refused, s_buildings.notReady);
    }

    // Of the last frame.
    if (const BuildingDraw::StockCounts& stock = BuildingDraw::LastStockCounts(); stock.groups || stock.left) {
        printf("; stock groups: %u by the player's programs, %u left to the game's (%u batches of another blend, %u without memory, %u not ready), %u batches in view", stock.groups, stock.left, stock.otherBlend,
            stock.noMemory, stock.notReady, stock.batches);
    }

    if (const GrassCounts grass = g_theGxDevicePtr->Grass() ? g_theGxDevicePtr->Grass()->Counts() : GrassCounts(); grass.bytes) {
        printf("; grass: %u draws for %u plants %s their depth, %u chunks and %u models kept in %.1f MB, chosen %u times, lamps %u + %u", grass.draws, grass.plants, grass.writesDepth ? "with" : "without", grass.chunks, grass.models, static_cast<double>(grass.bytes) / (1024.0 * 1024.0),
            grass.cullings, grass.lampGrounds, grass.lampPictures);
    }

    // Of all frames measured.
    uint32_t bareFrames = 0;
    uint32_t formerFrames = 0;
    uint32_t grassChanges = 0;
    GrassDraw::Counts mostGrass;

    for (const Frame& frame : s_frames) {
        const GrassDraw::Counts& grass = frame.grass;
        formerFrames += grass.isFormer;
        grassChanges += grass.isFormer != (&frame == &s_frames.front() ? grass : (&frame)[-1].grass).isFormer;

        if (!grass.isFormer) {
            bareFrames += grass.waiting != 0;
            mostGrass.waiting = std::max(mostGrass.waiting, grass.waiting);
            mostGrass.fadedWaiting = std::max(mostGrass.fadedWaiting, grass.fadedWaiting);
        }

        mostGrass.chunks = std::max(mostGrass.chunks, grass.chunks);
        mostGrass.set = std::max(mostGrass.set, grass.set);
    }

    if (mostGrass.chunks) {
        printf("; grass over all frames: %u drawn as before, %u changes between the two, %u with chunks that lack it, %u chunks at most and %u faded ones, of %u; %u plants set in a frame at most", formerFrames, grassChanges, bareFrames, mostGrass.waiting,
            mostGrass.fadedWaiting, mostGrass.chunks, mostGrass.set);
    }

    if (s_passes.bytes) {
        printf("; passes over the screen: %u draws of the occlusion, %u of the mask, %u lamps, %.1f MB", s_passes.occlusionDraws, s_passes.maskDraws, s_passes.lamps, static_cast<double>(s_passes.bytes) / (1024.0 * 1024.0));
    }

    if (s_fog.bytes) {
        printf("; lit fog: %u slices, %u bodies, %u steps, %.1f MB", s_fog.slices, s_fog.bodies, s_fog.steps, static_cast<double>(s_fog.bytes) / (1024.0 * 1024.0));
    }

    if (s_smoothing.bytes) {
        printf("; edges smoothed in %llu pictures, %.1f MB", static_cast<unsigned long long>(s_smoothing.pictures), static_cast<double>(s_smoothing.bytes) / (1024.0 * 1024.0));
    }

    putchar('\n');
    fflush(stdout);

    if (s_results) {
        fprintf(s_results, "%s,%s,%s,%zu,%.4f,%.4f,%.4f,%.4f,%.4f,%.0f,%.0f,%.2f,%zu,%.1f,%.1f,%.4f,%.4f\n", scene.name.c_str(), DEVICE_NAME, s_options.size.c_str(),
            totals.size(), total / count, median, slowest, (total - present - sleep) / count, present / count, draws / count, primitives / count, s_loadSeconds,
            scene.creatures.size(), drawn / count, culled / count, gpu / count, sleep / count);
        fflush(s_results);
    }
}

// ---- Scenes

static void SetStep(STEP step) {
    s_step = step;
    s_stepFrames = 0;
    s_idleFrames = 0;
}

/** Changes the window's size as the video options do. */
static void Restart() {
    char command[64];
    SStrPrintf(command, sizeof(command), "gxResolution %s", s_options.restart.c_str());
    ConsoleCommandExecute(command, 0);
    ConsoleCommandExecute("gxRestart", 0);
}

/** Makes the changes of -turn or -early. */
static void ChangeSettings(const std::vector<std::string>& changes) {
    for (const std::string& change : changes) {
        if (change.starts_with("WOW_")) {
            const size_t space = change.find(' ');
            SetEnvironmentVariableA(change.substr(0, space).c_str(), change.c_str() + space + 1);
        } else {
            ConsoleCommandExecute(change.c_str(), 0);
        }
    }
}

/** Prints how long the first frames after -turn were, between those before and those long after. */
static void WriteTurn() {
    const auto milliseconds = [](size_t first, size_t last) {
        std::vector<double> times;
        std::transform(s_frames.begin() + first, s_frames.begin() + last, std::back_inserter(times), [](const Frame& frame) { return (frame.total - frame.sleep) * 1000.0; });
        return times;
    };
    const auto median = [](std::vector<double> times) {
        std::sort(times.begin(), times.end());
        return times.empty() ? 0.0 : times[times.size() / 2];
    };
    const size_t turn = s_options.frames / 2;
    const size_t settled = std::min(turn + 10, s_frames.size());
    double wait = 0.0;

    for (size_t i = turn; i < s_frames.size(); i++) {
        wait = std::max(wait, s_frames[i].pipelines * 1000.0);
    }

    printf(" ");

    for (const std::string& command : s_options.turns) {
        printf(" %s", command.c_str());
    }

    printf(": median before %.3f ms, then", median(milliseconds(0, turn)));

    for (const double time : milliseconds(turn, settled)) {
        printf(" %.3f", time);
    }

    printf(", median after %.3f; longest wait for pipelines %.3f", median(milliseconds(settled, s_frames.size())), wait);
    // Whether a frame after the turn lacks models: those that wait are drawn by the programs of the game meanwhile.
    ModelFilePrograms::Counts before = {};
    ModelFilePrograms::Counts worst = { UINT32_MAX, 0, 0, 0, 0 };

    for (size_t i = 0; i < s_frames.size(); i++) {
        const ModelFilePrograms::Counts& models = s_frames[i].models;

        if (i < turn) {
            before = models;
        } else {
            worst = { std::min(worst.draws, models.draws), 0, std::max(worst.left, models.left), std::max(worst.late, models.late), 0 };
        }
    }

    printf("; models before: %u draws, %u batches left, %u models wait; after, in any frame: %u draws at least, %u batches left at most, %u models wait at most\n", before.draws, before.left, before.late,
        worst.draws == UINT32_MAX ? 0 : worst.draws, worst.left, worst.late);
}

/** Counts a frame of -first-sight that was presented. */
static void CountSight(double end) {
    const double frame = end - s_drawStart;
    s_sightStart = s_sightFrames++ ? s_sightStart : s_drawStart;

    if (s_buildings.drawn) {
        s_firstWalls = s_firstWalls ? s_firstWalls : end;
        s_allWalls = s_allWalls || s_buildings.loading ? s_allWalls : end;
    }

    if (s_sightFrames > 1 && frame > s_longestFrame) {
        s_longestFrame = frame;
        s_longestFrameNumber = s_sightFrames;
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    const uint32_t wait = GxPerfCounter(GxPerf_PipelineMicroseconds);
    s_longestPipelineWait = std::max(s_longestPipelineWait, wait);
    s_pipelineWaits += wait > 0;
#endif

    s_plainerFrames += s_unready.plainer > 0;

    if (s_unready.leftOut) {
        s_missingStart = s_missingFrames++ ? s_missingStart : s_drawStart;
        s_missingSeconds = end - s_missingStart;
    }
}

static void WriteSight(const Scene& scene) {
    printf("%s: first sight: longest frame %.2f ms, the %u. of %u; %u frames waited for pipelines, the longest %.2f ms; %u left surfaces out, for %.1f ms, and %u drew some plainer\n", scene.name.c_str(), s_longestFrame * 1000.0,
        s_longestFrameNumber, s_sightFrames, s_pipelineWaits, s_longestPipelineWait * 0.001, s_missingFrames, s_missingSeconds * 1000.0, s_plainerFrames);

    if (s_firstWalls) {
        printf("%s: first sight: the programs of the newer client drew walls after %.0f ms, and all they can after %.0f\n", scene.name.c_str(), (s_firstWalls - s_sightStart) * 1000.0, s_allWalls ? (s_allWalls - s_sightStart) * 1000.0 : -1.0);
    }
}

static void NextScene() {
    s_scene++;
    SetDeadline();
    SetStep(s_scene < s_scenes.size() ? STEP_OPEN : STEP_DONE);

    if (s_step == STEP_DONE) {
        if (s_options.shadows && !ShadowsProved()) {
            s_exitCode = EXIT_SCENE;
        }

        if (s_options.memory) {
            WorldClose();
            WorldPrintMemory("the end");
        }

        if (s_options.chunks) {
            WorldClose();
            ChunksMapClosed("the end");

            if (!ChunksEnd()) {
                s_exitCode = EXIT_SCENE;
            }
        }

        EventPostCloseEx(s_context);
    }
}

/** Puts the building of a scene in the map and the camera where all of it is seen. */
static bool OpenBuilding(Scene& scene) {
    CAaBox bounds;
    const C3Vector place(scene.position[0], scene.position[1], scene.position[2]);

    if (!WorldAddBuilding(scene.building.c_str(), place, bounds)) {
        printf("%s: missing or refused: %s\n", scene.name.c_str(), scene.building.c_str());
        return false;
    }

    const C3Vector middle((bounds.b.x + bounds.t.x) * 0.5f, (bounds.b.y + bounds.t.y) * 0.5f, (bounds.b.z + bounds.t.z) * 0.5f);
    const float radius = 0.5f * sqrtf((bounds.t.x - bounds.b.x) * (bounds.t.x - bounds.b.x) + (bounds.t.y - bounds.b.y) * (bounds.t.y - bounds.b.y)
        + (bounds.t.z - bounds.b.z) * (bounds.t.z - bounds.b.z));
    // The world sorts what it draws by distance, up to BUILDING_SORT_REACH: a group farther than that is not drawn.
    // The camera of a large building comes closer, into its box if it must, to keep every group within reach.
    const float distance = std::min(std::max(radius, 1.0f) * BUILDING_DISTANCE, std::max(BUILDING_SORT_REACH - radius, 0.0f)) * scene.distance;
    const float yaw = scene.yaw * DEGREE;
    const float pitch = scene.pitch * DEGREE;
    scene.position[0] = middle.x - cosf(pitch) * cosf(yaw) * distance;
    scene.position[1] = middle.y - cosf(pitch) * sinf(yaw) * distance;
    scene.position[2] = middle.z - sinf(pitch) * distance;
    C3Vector liquid;

    if (scene.insideLiquid && WorldBuildingLiquidPoint(liquid)) {
        scene.position[0] = liquid.x;
        scene.position[1] = liquid.y;
        scene.position[2] = liquid.z;
    } else if (scene.insideLiquid) {
        printf("%s: no liquid\n", scene.name.c_str());
    }

    C3Vector inside;
    float yawInside = 0.0f;

    if (scene.insideGroup != NOT_INSIDE && WorldBuildingInsidePoint(scene.insideGroup, inside, yawInside)) {
        scene.position[0] = inside.x;
        scene.position[1] = inside.y;
        scene.position[2] = inside.z;
        scene.yaw = scene.yawGiven ? scene.yaw : yawInside / DEGREE;
    } else if (scene.insideGroup != NOT_INSIDE) {
        printf("%s: no place inside\n", scene.name.c_str());
    }

    if (scene.hasEye) {
        scene.position[0] = place.x + scene.eye[0];
        scene.position[1] = place.y + scene.eye[1];
        scene.position[2] = place.z + scene.eye[2];
    }

    if (scene.withFog) {
        g_theGxDevicePtr->MasterEnableSet(GxMasterEnable_Fog, Gx_Enable);
    }

    WorldMoveCamera(C3Vector(scene.position[0], scene.position[1], scene.position[2]), scene.yaw * DEGREE, pitch);
    WorldSeeAsFarAs(distance + radius + 50.0f);

    for (Creature& creature : scene.creatures) {
        const float forward = creature.position.x;
        const float left = creature.position.y;
        const float facing = scene.yaw * DEGREE;
        creature.position = C3Vector(scene.position[0] + cosf(facing) * forward - sinf(facing) * left, scene.position[1] + sinf(facing) * forward + cosf(facing) * left, scene.position[2] - EYES);
        creature.facing = facing + 180.0f * DEGREE;
    }

    printf("%s: box %.0f by %.0f by %.0f yards\n", scene.name.c_str(), bounds.t.x - bounds.b.x, bounds.t.y - bounds.b.y, bounds.t.z - bounds.b.z);
    return true;
}

static void OpenScene() {
    Scene& scene = s_scenes[s_scene];
    // The clock must not go back, so each scene has its own moment. It comes from the whole list: a scene drawn alone
    // (-only) is then the same as after the others, but for the clouds, which go on from one scene to the next.
    ClockSet(scene.number * 0x100000);
    g_rndSeed.SetSeed(1);
    s_sceneStart = ClockRealSeconds();

    if (s_options.memory) {
        // What the place before holds while it is shown, then what stays once it is left.
        WorldPrintMemory("before leaving");
        WorldClose();
        WorldPrintMemory(scene.name.c_str());
    }

    if (s_options.chunks) {
        WorldClose();
        ChunksMapClosed(scene.name.c_str());
    }

    BuildingDraw::SetEnabled(!s_options.oldBuildings);
    BuildingDraw::UsePlayersPrograms(s_options.playersBuildings);
    ModelFilePrograms::SetEnabled(s_options.playersModels != 0);
    ModelFilePrograms::SetFailing(s_options.playersModels == 2);
    ModelFileParticles::SetEnabled(s_options.playersParticles);
    WorldSetPortals(s_options.portals);
    WorldSetDecals(s_options.decals != 0);
    WorldSetOwnGround(s_options.ownGround);
    WorldSetOcclusion(s_options.occlusion);
    const int32_t mapId = WorldFindMap(scene.map.c_str());
    const C3Vector position(scene.position[0], scene.position[1], scene.position[2]);

    if (mapId < 0 || !WorldOpen(mapId, position, scene.yaw * DEGREE, scene.pitch * DEGREE, scene.timeOfDay, scene.look)) {
        printf("%s: no map %s\n", scene.name.c_str(), scene.map.c_str());
        s_exitCode = EXIT_SCENE;
        NextScene();
        return;
    }

    if (!scene.building.empty() && !OpenBuilding(scene)) {
        s_exitCode = EXIT_SCENE;
        NextScene();
        return;
    }

    if (!EntitiesCreate(scene.creatures)) {
        s_exitCode = EXIT_SCENE;
        NextScene();
        return;
    }

    s_placed = false;
    s_redrawn = false;
    s_held = false;
    s_unready = {};
    s_unreadyStart = 0.0;
    s_groundLeft = 0;
    s_moveFrames = 0;
    SetStep(STEP_LOAD);
    s_longestFrame = 0.0;
    s_longestFrameNumber = 0;
    s_sightFrames = 0;
    s_firstWalls = s_allWalls = 0.0;
    s_longestPipelineWait = 0;
    s_pipelineWaits = 0;
    s_plainerFrames = 0;
    s_missingFrames = 0;
    s_missingSeconds = 0.0;
}

/** Whether the last frame was not yet what the scene looks like. */
static bool WaitsForDraws() {
    // Those whose textures are read become fewer. Others stay with the older drawing for good, and look right there.
    constexpr double GROUND_SEC = 2.0;
    const bool ground = s_groundLeft && ClockRealSeconds() - s_groundSince < GROUND_SEC;
    // Buildings whose programs of the player's files are on their way are drawn by the client's own programs meanwhile.
    // The models whose programs are on their way are drawn as before meanwhile: the picture waits for them, but not for ever.
    constexpr double MODELS_SEC = 30.0;
    const bool models = s_modelsLate && ClockRealSeconds() - s_modelsSince < MODELS_SEC;
    return models || (!s_options.unready && (s_unready.plainer || s_unready.leftOut || ground || s_passes.waiting || s_fog.waiting || s_smoothing.waiting || s_buildings.loading));
}

/** Puts the camera where the path of -move has it on this frame. */
static void MoveCamera() {
    const Scene& scene = s_scenes[s_scene];
    const float* move = s_options.move;
    const float phase = fmodf(static_cast<float>(++s_moveFrames) * FRAME_SEC, 2.0f * MOVE_SEC);
    const float seconds = phase < MOVE_SEC ? phase : 2.0f * MOVE_SEC - phase;
    const float yaw = scene.yaw * DEGREE;
    const C3Vector position(scene.position[0] + (cosf(yaw) * move[0] - sinf(yaw) * move[1]) * seconds,
        scene.position[1] + (sinf(yaw) * move[0] + cosf(yaw) * move[1]) * seconds, scene.position[2] + move[2] * seconds);
    WorldMoveCamera(position, yaw + move[3] * DEGREE * seconds, scene.pitch * DEGREE);
}

/** A frame of -formula. */
static void PaintFormula() {
    if (s_step == STEP_DONE) {
        return;
    }

    const FORMULA_STATE state = FormulaPaint(s_options.formula, s_options.out);

    if (state != FORMULA_RUNNING) {
        s_exitCode = state == FORMULA_ALIKE ? EXIT_DONE : EXIT_SCENE;
        SetStep(STEP_DONE);
        EventPostCloseEx(s_context);
    }
}

/** The only frame of -tables. */
static void PaintTables() {
    if (s_step == STEP_DONE) {
        return;
    }

    const std::string folder = s_options.out + "\\tables";
    s_exitCode = TablesReport(folder.c_str()) ? EXIT_DONE : EXIT_SCENE;
    SetStep(STEP_DONE);
    EventPostCloseEx(s_context);
}

/** The only frame of -light-places. */
static void PaintLightPlaces() {
    if (s_step == STEP_DONE) {
        return;
    }

    const std::string path = s_options.out + "\\light-places.txt";
    s_exitCode = LightPlacesWrite(path.c_str(), s_options.lightPlaces.c_str()) ? EXIT_DONE : EXIT_SCENE;
    SetStep(STEP_DONE);
    EventPostCloseEx(s_context);
}

/** The only frame of -light-frames. */
static void PaintLightFrames() {
    if (s_step == STEP_DONE) {
        return;
    }

    const std::string path = s_options.out + "\\light-frames.txt";
    s_exitCode = LightFramesWrite(path.c_str(), s_options.lightFrames.c_str(), s_options.lightLess.c_str()) ? EXIT_DONE : EXIT_SCENE;
    SetStep(STEP_DONE);
    EventPostCloseEx(s_context);
}

/** The only frame of -light. */
static void PaintLight() {
    if (s_step == STEP_DONE) {
        return;
    }

    const std::string path = s_options.out + "\\light-answers.txt";
    s_exitCode = LightAnswersWrite(path.c_str(), s_options.light) ? EXIT_DONE : EXIT_SCENE;
    SetStep(STEP_DONE);
    EventPostCloseEx(s_context);
}

/** A frame of -device. */
static void PaintDevice() {
    if (s_step == STEP_DONE) {
        return;
    }

    const DEVICE_STATE state = DevicePaint();

    if (state != DEVICE_RUNNING) {
        s_exitCode = state == DEVICE_RIGHT ? EXIT_DONE : EXIT_SCENE;
        SetStep(STEP_DONE);
        EventPostCloseEx(s_context);
    }
}

/** A frame of -materials. */
static void PaintMaterials() {
    if (s_step == STEP_DONE) {
        return;
    }

    const MATERIALS_STATE state = MaterialsPaint();

    if (state != MATERIALS_RUNNING) {
        s_exitCode = state == MATERIALS_RIGHT ? EXIT_DONE : EXIT_SCENE;
        SetStep(STEP_DONE);
        EventPostCloseEx(s_context);
    }
}

/** The only frame of -model-poses. */
static void PaintModelPoses() {
    if (s_step == STEP_DONE) {
        return;
    }

    s_exitCode = ModelPosesPaint(s_options.modelPoses, "model-poses.txt") ? EXIT_DONE : EXIT_SCENE;
    SetStep(STEP_DONE);
    EventPostCloseEx(s_context);
}

/** The only frame of -model-loads. */
static void PaintModelLoads() {
    if (s_step == STEP_DONE) {
        return;
    }

    s_exitCode = ModelLoadsPaint(s_options.modelLoads, s_options.modelLoadsEnd) == MODEL_LOADS_RIGHT ? EXIT_DONE : EXIT_SCENE;
    SetStep(STEP_DONE);
    EventPostCloseEx(s_context);
}

/** A frame of -groups. */
static void PaintGroups() {
    if (s_step == STEP_DONE) {
        return;
    }

    const GROUPS_STATE state = GroupsPaint(s_options.groups, s_options.out);

    if (state != GROUPS_RUNNING) {
        s_exitCode = state == GROUPS_ALIKE ? EXIT_DONE : EXIT_SCENE;
        SetStep(STEP_DONE);
        EventPostCloseEx(s_context);
    }
}

/** A frame of -particles 1. */
static void PaintParticles() {
    if (s_step == STEP_DONE) {
        return;
    }

    const PARTICLES_STATE state = ParticlesPaint(s_options.out);

    if (state != PARTICLES_RUNNING) {
        s_exitCode = state == PARTICLES_ALIKE ? EXIT_DONE : EXIT_SCENE;
        SetStep(STEP_DONE);
        EventPostCloseEx(s_context);
    }
}

/** A frame of -textures. */
static void PaintTextures() {
    if (s_step == STEP_DONE) {
        return;
    }

    const TEXTURES_STATE state = TexturesPaint();

    if (state != TEXTURES_RUNNING) {
        s_exitCode = state == TEXTURES_RIGHT ? EXIT_DONE : EXIT_SCENE;
        SetStep(STEP_DONE);
        EventPostCloseEx(s_context);
    }
}

/** At the picture of a scene, in its place: it stays on the screen, and is saved as the scene's. */
static void CompareShadows() {
    if (!ShadowsCompare(s_scenes[s_scene].name, s_options.out)) {
        s_exitCode = EXIT_SCENE;
    }
}

/** The screen layer: a frame of the scene. */
static void PaintScene(void* param, const RECTF* rect, const RECTF* visible, float elapsedSec) {
    ClockScope clock;

    if (s_options.formula) {
        PaintFormula();
        return;
    }

    if (s_options.device) {
        PaintDevice();
        return;
    }

    if (s_options.light) {
        PaintLight();
        return;
    }

    if (!s_options.lightPlaces.empty()) {
        PaintLightPlaces();
        return;
    }

    if (!s_options.lightFrames.empty()) {
        PaintLightFrames();
        return;
    }

    if (s_options.tables) {
        PaintTables();
        return;
    }

    if (s_options.materials) {
        PaintMaterials();
        return;
    }

    if (!s_options.modelLoads.empty()) {
        PaintModelLoads();
        return;
    }

    if (s_options.modelPoses) {
        PaintModelPoses();
        return;
    }

    if (s_options.groups) {
        PaintGroups();
        return;
    }

    if (s_options.particles == 1) {
        PaintParticles();
        return;
    }

    if (s_options.textures == 1) {
        PaintTextures();
        return;
    }

    if (s_step == STEP_OPEN) {
        OpenScene();
    }

    float worldSec = 0.0f;

    if (s_step == STEP_LOAD) {
        s_idleFrames = AsyncFileReadIsReading() || WaitsForDraws() ? 0 : s_idleFrames + 1;
        s_redrawn &= s_idleFrames > 0;
        AsyncFileReadWaitAll();

        if (s_idleFrames >= LOADED_IDLE_FRAMES && !s_placed) {
            for (const Creature& creature : s_scenes[s_scene].creatures) {
                WorldStandInBuilding(creature.position);
            }

            EntitiesPlace();
            s_placed = true;
            s_idleFrames = 0;
        } else if (s_idleFrames >= LOADED_IDLE_FRAMES && !s_redrawn) {
            // The other scenes keep the shadow maps of their load, and the time of the clouds: the pictures others are compared with have them.
            if (!s_scenes[s_scene].building.empty()) {
                WorldResetClouds();
                WorldRedrawShadows();
            }

            WorldRedrawClouds();

            s_redrawn = true;
        } else if (s_idleFrames >= LOADED_IDLE_FRAMES) {
            if (s_scenes[s_scene].building.empty()) {
                WorldStartClouds(s_scenes[s_scene].creatures.empty() ? CLOUD_ROW : CLOUD_ROW_CREATURES);
            } else {
                // The other of their two textures.
                WorldRedrawClouds();
            }

            s_loadSeconds = ClockRealSeconds() - s_sceneStart;

            if (s_options.queries && !s_scenes[s_scene].building.empty()) {
                BuildingLines lines;
                WorldCheckBuildingLines(s_options.queries, lines);
                printf("%s: lines: %u groups with a tree, %u without, %u not read, %llu faces, %llu in the trees, %llu lines, %llu hits, %llu where the slow answer is nearer, %llu other differences\n",
                    s_scenes[s_scene].name.c_str(), lines.groups, lines.groupsWithoutTree, lines.groupsNotRead, static_cast<unsigned long long>(lines.faces),
                    static_cast<unsigned long long>(lines.treeFaces), static_cast<unsigned long long>(lines.lines), static_cast<unsigned long long>(lines.hits),
                    static_cast<unsigned long long>(lines.grazed), static_cast<unsigned long long>(lines.different));

                printf("%s: light: root flags %x, ambient %08x, %u groups lit as inside, %u with vertex colours, %u with a second set, %u with an ambient colour of their own, mean of the first colours %.0f of 255\n",
                    s_scenes[s_scene].name.c_str(), lines.rootFlags, lines.rootAmbient, lines.groupsInside, lines.groupsWithColors, lines.groupsWithColors2, lines.groupsWithOwnAmbient,
                    lines.colorCount ? static_cast<double>(lines.colorSum) / static_cast<double>(lines.colorCount) : 0.0);

                printf("%s: light in the rooms: %u floors, %u with a lamp, %u unlike the rule of the walls, mean of the brightest colour %.1f of 255\n", s_scenes[s_scene].name.c_str(), lines.floors,
                    lines.floorsWithLamps, lines.floorsDifferent, lines.floors ? static_cast<double>(lines.floorSum) / lines.floors : 0.0);

                if (lines.different || lines.floorsDifferent) {
                    s_exitCode = EXIT_SCENE;
                }
            } else if (s_options.queries) {
                const Scene& scene = s_scenes[s_scene];
                const std::string path = s_options.out + "\\" + scene.name + "-queries.txt";

                if (!QueriesWrite(path.c_str(), C3Vector(scene.position[0], scene.position[1], scene.position[2]), s_options.queries)) {
                    printf("%s: could not write %s\n", scene.name.c_str(), path.c_str());
                    s_exitCode = EXIT_SCENE;
                }
            }

            if (s_scenes[s_scene].building.empty()) {
                TerrainCheckCamera(s_scenes[s_scene].name.c_str(), s_scenes[s_scene].position[0], s_scenes[s_scene].position[1], s_scenes[s_scene].position[2]);

                // High over the scene, where nothing else stands.
                if (!s_options.sizes.empty() && !TerrainCheckSizes(s_options.sizes.c_str(), s_scenes[s_scene].position[0], s_scenes[s_scene].position[1],
                        s_scenes[s_scene].position[2] + 800.0f, 4000)) {
                    s_exitCode = EXIT_SCENE;
                }
            }

            if (s_options.ground > 0.0f && s_scenes[s_scene].building.empty()) {
                TerrainCheckGround(s_scenes[s_scene].name.c_str(), s_scenes[s_scene].position[0], s_scenes[s_scene].position[1], s_options.ground);

                if (s_options.memory) {
                    WorldPrintMemory(s_scenes[s_scene].name.c_str());
                }
            }

            if (s_options.chunks && s_scenes[s_scene].building.empty()) {
                ChunksSceneLoaded(s_scenes[s_scene].name.c_str(), s_scenes[s_scene].position[0], s_scenes[s_scene].position[1], s_scenes[s_scene].position[2], s_options.hasFly,
                    s_scenes[s_scene].position[0] + s_options.fly[0], s_scenes[s_scene].position[1] + s_options.fly[1]);
            }

            if (s_options.plain) {
                ParticlesMakePlain(s_options.plain);
            }

            g_rndSeed.SetSeed(1);
            SetStep(STEP_WARM_UP);
        }
    }

    // The flight of -chunks comes before the warm-up, and its frames are not counted.
    // It does not wait for the files: tiles are on their way while it goes on.
    if (s_step == STEP_WARM_UP && s_options.chunks && ChunksFlying()) {
        if (ChunksFly()) {
            ClockAdvance(17);
            WorldDrawFrame(FRAME_SEC);
        } else {
            // The map is closed as it is, and the scene has no picture.
            NextScene();
        }

        return;
    }

    if (s_step == STEP_WARM_UP) {
        AsyncFileReadWaitAll();

        if (s_held) {
            WorldSetClouds(s_clouds);
        } else {
            const uint32_t left = s_options.warmup - std::min(++s_stepFrames, s_options.warmup);
            s_takePicture = left % PICTURE_FRAMES == 0 && left / PICTURE_FRAMES < s_options.pictures;
            worldSec = FRAME_SEC;
        }

        if (s_takePicture && !s_held) {
            s_clouds = WorldGetClouds();
        }
    } else if (s_step == STEP_MEASURE) {
        worldSec = FRAME_SEC;
    }

    if (worldSec > 0.0f) {
        if (s_options.still && (s_step == STEP_MEASURE || s_stepFrames + (s_options.pictures - 1) * PICTURE_FRAMES > s_options.warmup)) {
            worldSec = 0.0f;
        } else {
            // 17, 17, 16 ms: 1/60 s.
            ClockAdvance(s_stepFrames % 3 ? 17 : 16);
        }

        if (std::any_of(std::begin(s_options.move), std::end(s_options.move), [](float speed) { return speed != 0.0f; })) {
            MoveCamera();
        }
    }

    if (s_step != STEP_DONE) {
        s_drawStart = ClockRealSeconds();
        WorldDrawFrame(worldSec, s_options.shadows && s_takePicture ? CompareShadows : nullptr);
    }
}

extern "C" {
void __real__Z14GxScenePresentv();

/** The linker's --wrap: every present comes here (CMakeLists.txt). */
void __wrap__Z14GxScenePresentv() {
    s_unready = g_theGxDevicePtr->World() ? g_theGxDevicePtr->World()->Unready() : UnreadyDraws();
    s_buildings = s_options.playersBuildings && g_theGxDevicePtr->Buildings() ? g_theGxDevicePtr->Buildings()->Counts() : BuildingCounts();
    s_passes = g_theGxDevicePtr->ScreenPasses() ? g_theGxDevicePtr->ScreenPasses()->Use() : ScreenPassUse();
    s_fog = g_theGxDevicePtr->ScreenFog() ? g_theGxDevicePtr->ScreenFog()->Use() : ScreenFogUse();
    s_smoothing = g_theGxDevicePtr->EdgeSmoothing() ? g_theGxDevicePtr->EdgeSmoothing()->Use() : EdgeSmoothingUse();
    s_models = ModelFilePrograms::FrameCounts();
    s_particles = ModelFileParticles::FrameCounts();

    if (s_options.fade < 1.0f && World::s_m2Scene) {
        for (CM2Model* model = World::s_m2Scene->m_modelList; model; model = model->m_sceneNext) {
            model->SetBaseAlpha(s_options.fade);
        }
    }

    if (s_options.fadeFar < 1.0f) {
        // A range that no distance matters for.
        constexpr float RANGE = 1.0e8f;

        for (uint32_t level = 0; level < 5; level++) {
            CWorldScene::s_fadeRangeDefault[level] = RANGE;
            CWorldScene::s_fadeDistMin[level] = (s_options.fadeFar - 1.0f) * RANGE;
            CWorldScene::s_fadeDistMinSqr[level] = 0.0f;
        }
    }

    if (s_models.late != s_modelsLate) {
        s_modelsLate = s_models.late;
        s_modelsSince = ClockRealSeconds();
    }

    if (const uint32_t left = GroundDraw::LastView().left; left != s_groundLeft) {
        s_groundLeft = left;
        s_groundSince = ClockRealSeconds();
    }

    s_held = s_takePicture && WaitsForDraws();
    const bool picture = s_takePicture && !s_held;

    if (picture) {
        TakePicture(s_scenes[s_scene]);

        if (s_options.particles == 2 && !ParticlesCheckScene(s_scenes[s_scene].name.c_str())) {
            s_exitCode = EXIT_SCENE;
        }

        const std::string hits = s_options.out + "\\" + s_scenes[s_scene].name + "-hits.txt";

        if (s_options.hits && !ModelHitsWrite(hits.c_str(), s_scenes[s_scene].name.c_str(), s_options.hits)) {
            printf("%s: nothing written to %s\n", s_scenes[s_scene].name.c_str(), hits.c_str());
            s_exitCode = EXIT_SCENE;
        }

        if (s_options.seen) {
            WorldPrintLight(s_scenes[s_scene].name.c_str());

            if (!ModelSeenWrite((s_options.out + "\\" + s_scenes[s_scene].name + "-seen.txt").c_str())) {
                s_exitCode = EXIT_SCENE;
            }
        }

        s_takePicture = false;
    }

    const double start = ClockRealSeconds();
    __real__Z14GxScenePresentv();
    const double end = ClockRealSeconds();

    if (s_options.firstSight && !picture && (s_step == STEP_LOAD || s_step == STEP_WARM_UP)) {
        CountSight(end);
    }

    if (!WaitsForDraws()) {
        s_unreadyStart = 0.0;
    } else if (!s_unreadyStart) {
        s_unreadyStart = end;
    }

    if (s_unreadyStart && end - s_unreadyStart > UNREADY_SEC && (s_step == STEP_LOAD || s_step == STEP_WARM_UP)) {
        printf("%s: no picture: after %.0f s %u draws still show something plainer and %u nothing\n", s_scenes[s_scene].name.c_str(), UNREADY_SEC, s_unready.plainer, s_unready.leftOut);
        s_exitCode = EXIT_SCENE;
        s_takePicture = false;
        NextScene();
    } else if (picture && s_stepFrames >= s_options.warmup) {
        if (s_options.firstSight) {
            WriteSight(s_scenes[s_scene]);
        }

        s_frames.clear();
        SetStep(STEP_MEASURE);
    } else if (s_step == STEP_WARM_UP && s_stepFrames == s_options.warmup / 2 && !s_options.earlyTurns.empty()) {
        ChangeSettings(s_options.earlyTurns);
    } else if (s_step == STEP_WARM_UP && !s_scene && s_stepFrames == s_options.warmup / 2 && !s_options.restart.empty()) {
        Restart();
    } else if (s_step == STEP_MEASURE) {
        // The first few frames after the picture pay for its read back.
        if (++s_stepFrames > 10) {
            SetEvent(s_measureEvent);
            Frame frame = { end - s_lastPresentEnd, end - start, s_slept, 0, 0, 0.0, 0.0, EntitiesCount(), s_models };
#ifdef WOWDECOMP_DEBUG_FEATURES
            frame.draws = GxPerfCounter(GxPerf_Batches);
            frame.primitives = GxPerfCounter(GxPerf_Primitives);
            frame.gpu = GxPerfCounter(GxPerf_GpuMicroseconds) * 0.000001;
            frame.pipelines = GxPerfCounter(GxPerf_PipelineMicroseconds) * 0.000001;
#endif
            frame.grass = GrassDraw::LastView();
            s_frames.push_back(frame);
        }

        if (s_frames.size() == s_options.frames / 2) {
            ChangeSettings(s_options.turns);
        }

        if (const size_t after = s_frames.size() - std::min<size_t>(s_frames.size(), s_options.frames / 2); after && after <= s_options.turnPictures && !s_options.turns.empty()) {
            TakePicture(s_scenes[s_scene], static_cast<uint32_t>(after));
        }

        if (s_frames.size() >= s_options.frames) {
            ResetEvent(s_measureEvent);
            WriteResults(s_scenes[s_scene]);

            if (!s_options.turns.empty()) {
                WriteTurn();
            }

            NextScene();
        }
    }

    s_lastPresentEnd = end;
    s_slept = 0.0;
}

uint32_t __real__ZN11SSyncObject4WaitEj(SSyncObject* object, uint32_t timeoutMs);

/**
 * The linker's --wrap: every wait for an object comes here. On the main thread only the event loop waits for a finite time, and all of
 * that wait counts, whatever ends it: a frame of less than a millisecond sleeps until the next, and the shorter the work the longer
 * the sleep.
 */
uint32_t __wrap__ZN11SSyncObject4WaitEj(SSyncObject* object, uint32_t timeoutMs) {
    if (!timeoutMs || timeoutMs == INFINITE || GetCurrentThreadId() != s_mainThread) {
        return __real__ZN11SSyncObject4WaitEj(object, timeoutMs);
    }

    const double start = ClockRealSeconds();
    const uint32_t result = __real__ZN11SSyncObject4WaitEj(object, timeoutMs);
    s_slept += ClockRealSeconds() - start;
    return result;
}
}

// ---- Engine

static int32_t InitializeContext(const void* data, void* param) {
    StartupInitializeServices();
    SysMsgInitialize();
    WowSysMessageOutput::Initialize();
    ClientDBInitialize();
    FrameScript_Initialize(0);
    SI2::Init(0);
    CCharacterComponent::Initialize();
    CWorldParam::Initialize();
    CWorld::Initialize();
    ShadowInit();
    GxuLightInitialize();
    GxuLightSetGridSize(16.665f);
    WorldInitialize();
    ChunksStart(s_options.chunks);
    // Above the interface's layer (1), which it covers, and under the console's (6).
    ScrnLayerCreate(nullptr, 1.5f, SCRN_LAYER_FULLSCREEN_VIEWPORT, nullptr, PaintScene, &s_layer);
    ClockFixRandom();
    return 1;
}

static int32_t DestroyContext(const void* data, void* param) {
    WorldShutdown();
    CCharacterComponent::Destroy();
    SI2::ShutDown(0);
    FrameScript_Destroy();
    WowSysMessageOutput::Shutdown();
    ClientDBShutdown();
    SysMsgShutdown();
    StartupDestroyServices();
    return 1;
}

/** The settings of every run: a window, no limit on the frames, the highest quality of the client's video options. */
static bool WriteConfig() {
    CreateDirectoryA("WTF", nullptr);
    FILE* file = fopen("WTF\\RenderBench.wtf", "w");

    if (!file) {
        return false;
    }

    fprintf(file, "SET gxResolution \"%s\"\n", s_options.size.c_str());
    fputs("SET hwDetect \"0\"\nSET videoOptionsVersion \"3\"\nSET gxWindow \"1\"\nSET gxMaximize \"0\"\nSET gxVSync \"0\"\n"
          "SET gxFixLag \"0\"\nSET gxMultisample \"1\"\nSET maxFPS \"0\"\nSET maxFPSBk \"0\"\nSET Sound_EnableAllSound \"0\"\n"
          "SET farclip \"1277\"\nSET horizonFarclipScale \"4\"\nSET environmentDetail \"1.5\"\nSET groundEffectDensity \"64\"\n"
          "SET groundEffectDist \"140\"\nSET particleDensity \"1\"\nSET weatherDensity \"3\"\nSET projectedTextures \"1\"\n"
          "SET extShadowQuality \"5\"\nSET specular \"1\"\nSET textureFilteringMode \"5\"\nSET baseMip \"0\"\nSET ffxGlow \"1\"\n",
        file);

    for (const std::string& cvar : s_options.cvars) {
        const size_t equal = cvar.find('=');
        fprintf(file, "SET %s \"%s\"\n", cvar.substr(0, equal).c_str(), cvar.substr(equal + 1).c_str());
    }

    return fclose(file) == 0;
}

/**
 * Prints where a crash comes from and ends the process. The addresses are those of the executable's own image (base
 * 0x140000000), for llvm-symbolizer or addr2line.
 */
static LONG WINAPI OnCrash(EXCEPTION_POINTERS* info) {
    const HANDLE process = GetCurrentProcess();
    const DWORD64 base = reinterpret_cast<DWORD64>(GetModuleHandleA(nullptr));
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    printf("crash %08lx, address %p\n", info->ExceptionRecord->ExceptionCode,
        info->ExceptionRecord->NumberParameters > 1 ? reinterpret_cast<void*>(info->ExceptionRecord->ExceptionInformation[1]) : nullptr);

    CONTEXT context = *info->ContextRecord;
    STACKFRAME64 frame = {};
    frame.AddrPC.Offset = context.Rip;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrStack.Offset = context.Rsp;
    frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
    SymInitialize(process, nullptr, TRUE);

    for (int i = 0; i < 40 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr) && frame.AddrPC.Offset; i++) {
        const DWORD64 offset = frame.AddrPC.Offset - base;

        if (offset < headers->OptionalHeader.SizeOfImage) {
            printf("  0x%llx\n", 0x140000000ull + offset);
        } else {
            char module[MAX_PATH] = "?";
            const DWORD64 moduleBase = SymGetModuleBase64(process, frame.AddrPC.Offset);
            GetModuleFileNameA(reinterpret_cast<HMODULE>(moduleBase), module, sizeof(module));
            printf("  %s+0x%llx\n", module, frame.AddrPC.Offset - moduleBase);
        }
    }

    fflush(nullptr);
    TerminateProcess(process, EXIT_SCENE);
    return EXCEPTION_EXECUTE_HANDLER;
}

/** Prints a fatal error of the engine and ends the process, in place of its message box. */
static int32_t STORMAPI OnFatalError(uint32_t error, const char* description, const char* file, int32_t line, const char* text) {
    printf("engine error %08x: %s\n%s:%d\n%s\n", error, description ? description : "", file ? file : "", line, text ? text : "");
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), EXIT_SCENE);
    return 0;
}

/**
 * Gives the window the size asked for when the client chose one of the monitor's modes instead: the pictures of a larger
 * monitor can then be measured on any. Windows keeps a window with a frame inside the screen, one without is free.
 */
static bool SetWindowSize() {
    const HWND window = static_cast<HWND>(g_theGxDevicePtr->DeviceWindow());
    int width = 0;
    int height = 0;
    RECT client = {};

    if (sscanf(s_options.size.c_str(), "%dx%d", &width, &height) != 2 || !GetClientRect(window, &client)) {
        return false;
    }

    if (client.right == width && client.bottom == height) {
        return true;
    }

    SetWindowLongPtrA(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowPos(window, nullptr, 0, 0, width, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSENDCHANGING | SWP_FRAMECHANGED);
    return GetClientRect(window, &client) && client.right == width && client.bottom == height;
}

static int RunEngine() {
    StormInitialize();
    SetUnhandledExceptionFilter(OnCrash);
    SErrRegisterHandler(OnFatalError);
    SErrSetLogTitleString("RenderBench");
    int32_t option = 1;
    StormSetOption(10, &option, sizeof(option));
    option = 1;
    StormSetOption(11, &option, sizeof(option));

    // The settings are the run folder's: CVar::Initialize makes a WTF folder in the base path, which only then becomes
    // the game's, never written to.
    SFile::SetBasePath((s_options.run + "\\").c_str());
    ConsoleInitializeClientCommand();
    CVar::Initialize("RenderBench.wtf");
    CVar::ArchiveCodeRegisteredOnly();

    if (!StartupOpenData((s_options.data + "\\").c_str())) {
        printf("no game data in %s\\Data\n", s_options.data.c_str());
        return EXIT_START;
    }

    if (s_options.terrain >= 0) {
        const bool read = TerrainCheck(static_cast<uint32_t>(s_options.terrain), s_options.layers.empty() ? nullptr : s_options.layers.c_str());
        StartupCloseData();
        s_step = STEP_DONE;
        return read ? EXIT_DONE : EXIT_SCENE;
    }

    if (s_options.models >= 0) {
        const bool read = ModelsCheck(static_cast<uint32_t>(s_options.models), s_options.modelKinds & 11, (s_options.modelKinds & 4) ? (s_options.run + "\\model-samples").c_str() : nullptr);
        StartupCloseData();
        s_step = STEP_DONE;
        return read ? EXIT_DONE : EXIT_SCENE;
    }

    if (s_options.modelBatches) {
        const bool same = ModelBatchesCheck(s_options.modelBatches);
        StartupCloseData();
        s_step = STEP_DONE;
        return same ? EXIT_DONE : EXIT_SCENE;
    }

    if (s_options.buildings >= 0) {
        const bool read = BuildingsCheck(static_cast<uint32_t>(s_options.buildings));
        StartupCloseData();
        s_step = STEP_DONE;
        return read ? EXIT_DONE : EXIT_SCENE;
    }

    if (s_options.textures == 2) {
        const bool read = TexturesCheck();
        StartupCloseData();
        s_step = STEP_DONE;
        return read ? EXIT_DONE : EXIT_SCENE;
    }

    BaseInitializeGlobal();
    EventInitialize(1, 0);
    OsTimeStartup(static_cast<OsTimeManager::TimingMethod>(0));
    g_startup_StringsDB.Load();
    ConsoleDeviceInitialize("RenderBench", 1, 1);

    if (!g_theGxDevicePtr) {
        printf("the graphics device does not start\n");
        return EXIT_START;
    }

    if (!SetWindowSize()) {
        printf("the window cannot have %s\n", s_options.size.c_str());
        return EXIT_START;
    }

    OsIMEInitialize();
    s_context = EventCreateContextEx(1, InitializeContext, DestroyContext, 0, 0);

    if (!s_context) {
        return EXIT_START;
    }

    EventDoMessageLoop();

    OsIMEDestroy();
    OsTimeShutdown();
    EventDestroy();
    ConsoleDeviceDestroy();
    CVar::Destroy();
    ConsoleCommandDestroy();
    BaseDestroyGlobal();
    StartupCloseData();
    StormDestroy();

    if (s_step != STEP_DONE && !s_exitCode) {
        printf("closed before the end\n");
        return EXIT_SCENE;
    }

    return s_exitCode;
}

// ---- Command line

/** The words after the time: see USAGE. */
static bool ParseLook(const char* text, WorldLook& look) {
    static const char* const s_weathers[] = { "", "rain", "snow", "sand" }; // WEATHER_EFFECT_*
    char word[64];
    int length = 0;

    for (; sscanf(text, "%63s%n", word, &length) == 1; text += length) {
        if (!strncmp(word, "weather=", 8)) {
            const auto weather = std::find_if(std::begin(s_weathers) + 1, std::end(s_weathers), [&](const char* name) { return !strcmp(name, word + 8); });

            if (weather == std::end(s_weathers)) {
                return false;
            }

            look.weather = static_cast<uint32_t>(weather - std::begin(s_weathers));
        } else if (!strncmp(word, "effect=", 7)) {
            look.screenEffect = atoi(word + 7);
        } else if (sscanf(word, "view=%f,%f,%f,%f", &look.left, &look.right, &look.bottom, &look.top) != 4) {
            return false;
        }
    }

    return look.left < look.right && look.bottom < look.top;
}

static bool ParseScene(const char* line, Scene& scene) {
    char name[64];
    char map[64];
    int hours;
    int minutes;
    int length = 0;
    const int count = sscanf(line, "%63s %63s %f %f %f %f %f %d:%d%n", name, map, &scene.position[0], &scene.position[1], &scene.position[2], &scene.yaw, &scene.pitch, &hours, &minutes, &length);

    if (count != 9 || strpbrk(name, "\\/:*?\"<>|,") || hours < 0 || hours > 23 || minutes < 0 || minutes > 59 || !ParseLook(line + length, scene.look)) {
        return false;
    }

    scene.name = name;
    scene.map = map;
    scene.timeOfDay = hours * 60 + minutes;
    return true;
}

/** A block of creatures (see USAGE). */
static bool ParseBlock(const char* line, std::vector<Creature>& creatures) {
    static const uint32_t ANIMATIONS[] = { ANIM_STAND, ANIM_RUN, ANIM_WALK, ANIM_READY_UNARMED };
    int count;
    C3Vector front(0.0f, 0.0f, 0.0f);
    float facing;
    float spacing;
    int columns;
    float scale;
    int read = 0;

    if (sscanf(line, "%d %f %f %f %f %f %d %f%n", &count, &front.x, &front.y, &front.z, &facing, &spacing, &columns, &scale, &read) != 8 || count < 1 || columns < 1) {
        return false;
    }

    std::vector<std::pair<int, int>> displays;
    int display;
    int length;

    for (line += read; sscanf(line, "%d%n", &display, &length) == 1; line += length) {
        int weapon = 0;
        int weaponLength = 0;

        if (sscanf(line + length, ":%d%n", &weapon, &weaponLength) == 1) {
            length += weaponLength;
        }

        displays.emplace_back(display, weapon);
    }

    if (displays.empty() || line[strspn(line, " \t\r\n")]) {
        return false;
    }

    if (s_options.creatures) {
        count = static_cast<int>(s_options.creatures);
    }

    facing *= DEGREE;

    for (int i = 0; i < count; i++) {
        const float side = (static_cast<float>(i % columns) - static_cast<float>(columns - 1) * 0.5f) * spacing;
        const float back = static_cast<float>(i / columns) * spacing;
        const size_t turn = static_cast<size_t>(i) / displays.size() + static_cast<size_t>(i);
        Creature creature;
        creature.display = displays[static_cast<size_t>(i) % displays.size()].first;
        creature.weapon = displays[static_cast<size_t>(i) % displays.size()].second;
        creature.position = C3Vector(front.x - cosf(facing) * back - sinf(facing) * side, front.y - sinf(facing) * back + cosf(facing) * side, front.z);
        creature.facing = facing;
        creature.scale = scale;
        creature.animation = ANIMATIONS[turn % std::size(ANIMATIONS)];
        creature.phase = static_cast<uint32_t>(i) * 377 % 5000;
        creatures.push_back(creature);
    }

    return true;
}

static bool ParseCreature(const char* line, std::vector<Creature>& creatures) {
    Creature creature;
    creature.position = C3Vector(0.0f, 0.0f, 0.0f);
    creature.weapon = 0;

    if (sscanf(line, "%d %f %f %f %f %f %u %u %d", &creature.display, &creature.position.x, &creature.position.y, &creature.position.z, &creature.facing, &creature.scale, &creature.animation, &creature.phase, &creature.weapon) < 8) {
        return false;
    }

    creature.facing *= DEGREE;
    creatures.push_back(creature);
    return true;
}

/** What follows the name of a building: see USAGE. */
static bool ParseBuildingWord(const std::string& word, Scene& scene) {
    const char* const text = word.c_str();
    char map[64];
    int hours = 0;
    int minutes = 0;

    if (word == "inside") {
        scene.insideGroup = -1;
        scene.pitch = 0.0f;
        return true;
    }

    if (sscanf(text, "group=%d", &scene.insideGroup) == 1) {
        scene.pitch = 0.0f;
        return scene.insideGroup >= 0;
    }

    if (sscanf(text, "time=%d:%d", &hours, &minutes) == 2) {
        scene.timeOfDay = hours * 60 + minutes;
        return scene.timeOfDay >= 0 && scene.timeOfDay < 24 * 60;
    }

    if (sscanf(text, "yaw=%f", &scene.yaw) == 1) {
        scene.yawGiven = true;
        return true;
    }

    if (sscanf(text, "at=%63[^:]:%f:%f:%f", map, &scene.position[0], &scene.position[1], &scene.position[2]) == 4) {
        scene.map = map;
        scene.withFog = true;
        return true;
    }

    Creature creature = {};

    if (sscanf(text, "creature=%d:%f:%f", &creature.display, &creature.position.x, &creature.position.y) == 3) {
        creature.scale = 1.0f;
        scene.creatures.push_back(creature);
        return true;
    }

    if (sscanf(text, "eye=%f:%f:%f", &scene.eye[0], &scene.eye[1], &scene.eye[2]) == 3) {
        scene.hasEye = true;
        return true;
    }

    if (!word.compare(0, 5, "name=")) {
        scene.name = word.substr(5);
        return !scene.name.empty();
    }

    return sscanf(text, "pitch=%f", &scene.pitch) == 1 || (sscanf(text, "near=%f", &scene.distance) == 1 && scene.distance > 0.0f);
}

/** A scene for each building of -building, in a corner of a map where there is no land. */
static bool LoadBuildingScenes() {
    for (const std::string& building : s_options.building) {
        const std::string file = building.substr(0, building.find(','));
        Scene scene = {};
        const size_t start = file.find_last_of("\\/") + 1;
        scene.number = static_cast<uint32_t>(s_scenes.size()) + 1;
        scene.name = file.substr(start, file.rfind('.') - start);
        scene.map = "0";
        scene.position[0] = 16000.0f;
        scene.position[1] = 16000.0f;
        scene.position[2] = 200.0f;
        scene.yaw = 35.0f;
        scene.pitch = -25.0f;
        scene.timeOfDay = 12 * 60;
        scene.building = file;

        for (size_t comma = building.find(','); comma != std::string::npos;) {
            const size_t next = building.find(',', comma + 1);

            if (!ParseBuildingWord(building.substr(comma + 1, next == std::string::npos ? next : next - comma - 1), scene)) {
                printf("not a building: %s\n", building.c_str());
                return false;
            }

            comma = next;
        }

        s_scenes.push_back(scene);
    }

    for (const std::string& file : s_options.buildingLiquid) {
        Scene scene = {};
        const size_t start = file.find_last_of("\\/") + 1;
        scene.number = static_cast<uint32_t>(s_scenes.size()) + 1;
        scene.name = file.substr(start, file.rfind('.') - start) + "-liquid";
        scene.map = "0";
        scene.position[0] = 16000.0f;
        scene.position[1] = 16000.0f;
        scene.position[2] = 200.0f;
        scene.yaw = 35.0f;
        scene.pitch = -10.0f;
        scene.timeOfDay = 12 * 60;
        scene.building = file;
        scene.insideLiquid = true;
        s_scenes.push_back(scene);
    }

    return true;
}

/** The buildings of a file, one a line, as after -building. */
static bool ReadBuildingList(const char* path) {
    FILE* const file = fopen(path, "r");
    char line[1024];

    if (!file) {
        printf("could not read %s\n", path);
        return false;
    }

    while (fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\t\r\n")] = '\0';

        if (*line && *line != '#') {
            s_options.building.push_back(line);
        }
    }

    fclose(file);
    return true;
}

static bool LoadScenes() {
    std::vector<std::string> lines;

    if (!s_options.building.empty() || !s_options.buildingLiquid.empty()) {
        return LoadBuildingScenes();
    }

    if (s_options.scenes.empty()) {
        lines.assign(std::begin(DEFAULT_SCENES), std::end(DEFAULT_SCENES));
    } else {
        FILE* file = fopen(s_options.scenes.c_str(), "r");
        char line[1024];

        if (!file) {
            printf("could not read %s\n", s_options.scenes.c_str());
            return false;
        }

        while (fgets(line, sizeof(line), file)) {
            lines.push_back(line);
        }

        fclose(file);
    }

    uint32_t number = 0;
    // The scene the creatures are for; none when it is left out (-only).
    Scene* scene = nullptr;

    for (std::string& line : lines) {
        line = line.substr(0, line.find('#'));

        const size_t first = line.find_first_not_of(" \t\r\n");

        if (first == std::string::npos) {
            continue;
        }

        if (line[first] == '+' || line[first] == '*') {
            std::vector<Creature> creatures;
            const char* text = line.c_str() + first + 1;

            if (!number || !(line[first] == '+' ? ParseCreature(text, creatures) : ParseBlock(text, creatures))) {
                printf("not a creature: %s\n", line.c_str());
                return false;
            }

            if (scene) {
                scene->creatures.insert(scene->creatures.end(), creatures.begin(), creatures.end());
            }

            continue;
        }

        Scene next;

        if (!ParseScene(line.c_str(), next)) {
            printf("not a scene: %s\n", line.c_str());
            return false;
        }

        next.number = ++number;
        scene = nullptr;

        if (s_options.only.empty() || std::find(s_options.only.begin(), s_options.only.end(), next.name) != s_options.only.end()) {
            s_scenes.push_back(next);
            scene = &s_scenes.back();
        }
    }

    if (s_scenes.empty()) {
        printf("no scene to draw\n");
        return false;
    }

    return true;
}

static std::string FullPath(const std::string& path) {
    char full[MAX_PATH];
    const DWORD length = GetFullPathNameA(path.c_str(), sizeof(full), full, nullptr);
    std::string result = length && length < sizeof(full) ? full : path;

    while (result.size() > 3 && (result.back() == '\\' || result.back() == '/')) {
        result.pop_back();
    }

    return result;
}

static int Usage() {
    fputs(USAGE, stdout);
    return EXIT_ARGUMENTS;
}

static int Compare(int argc, char** argv) {
    std::vector<const char*> paths;
    uint32_t threshold = 8;

    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "-threshold") && i + 1 < argc) {
            threshold = static_cast<uint32_t>(atoi(argv[++i]));
        } else {
            paths.push_back(argv[i]);
        }
    }

    if (paths.size() < 2 || paths.size() > 3) {
        return Usage();
    }

    Image a;
    Image b;

    if (!ImageReadBmp(paths[0], a) || !ImageReadBmp(paths[1], b)) {
        printf("could not read the pictures\n");
        return EXIT_ARGUMENTS;
    }

    ImageDifference result;
    Image difference;

    if (!ImageCompare(a, b, threshold, 8, result, difference)) {
        printf("the pictures have different sizes: %ux%u and %ux%u\n", a.width, a.height, b.width, b.height);
        return EXIT_ARGUMENTS;
    }

    printf("mean difference %.4f, %.4f%% of the pixels over %u, largest %u\n", result.mean, result.share * 100.0, threshold, result.largest);

    if (paths.size() == 3 && !ImageWriteBmp(paths[2], difference)) {
        printf("could not write %s\n", paths[2]);
        return EXIT_ARGUMENTS;
    }

    return EXIT_DONE;
}

static int Run(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "-compare")) {
        return Compare(argc, argv);
    }

    for (int i = 1; i < argc; i += 2) {
        const std::string option = argv[i];

        if (i + 1 >= argc) {
            return Usage();
        }

        const char* value = argv[i + 1];

        if (option == "-data") {
            s_options.data = value;
        } else if (option == "-size") {
            s_options.size = value;
        } else if (option == "-restart") {
            s_options.restart = value;
        } else if (option == "-run") {
            s_options.run = value;
        } else if (option == "-out") {
            s_options.out = value;
        } else if (option == "-scenes") {
            s_options.scenes = value;
        } else if (option == "-only") {
            s_options.only.push_back(value);
        } else if (option == "-creatures") {
            s_options.creatures = static_cast<uint32_t>(std::max(atoi(value), 1));
        } else if (option == "-frames") {
            s_options.frames = static_cast<uint32_t>(std::max(atoi(value), 1));
        } else if (option == "-warmup") {
            s_options.warmup = static_cast<uint32_t>(std::max(atoi(value), 1));
        } else if (option == "-limit") {
            s_options.limit = static_cast<uint32_t>(std::max(atoi(value), 1));
        } else if (option == "-building-liquid") {
            s_options.buildingLiquid.push_back(value);
        } else if (option == "-building") {
            s_options.building.push_back(value);
        } else if (option == "-terrain") {
            s_options.terrain = std::max(atoi(value), 0);
        } else if (option == "-building-list") {
            if (!ReadBuildingList(value)) {
                return EXIT_ARGUMENTS;
            }
        } else if (option == "-old-buildings") {
            s_options.oldBuildings = atoi(value);
        } else if (option == "-portals") {
            s_options.portals = atoi(value);

            if (!WorldSetPortals(s_options.portals)) {
                puts("-portals 0 needs a program built with the debug features");
                return EXIT_ARGUMENTS;
            }
        } else if (option == "-occlusion") {
            s_options.occlusion = atoi(value) != 0;
        } else if (option == "-memory") {
            s_options.memory = atoi(value);
        } else if (option == "-first-sight") {
            s_options.firstSight = atoi(value);
        } else if (option == "-unready") {
            s_options.unready = atoi(value);
        } else if (option == "-models") {
            s_options.models = std::max(atoi(value), 0);
        } else if (option == "-model-kinds") {
            s_options.modelKinds = static_cast<uint32_t>(atoi(value));
        } else if (option == "-model-batches") {
            s_options.modelBatches = static_cast<uint32_t>(atoi(value)) & 7;
        } else if (option == "-buildings") {
            s_options.buildings = std::max(atoi(value), 0);
        } else if (option == "-tables") {
            s_options.tables = atoi(value) != 0;
        } else if (option == "-light-places") {
            s_options.lightPlaces = value;
        } else if (option == "-light-frames") {
            s_options.lightFrames = value;
        } else if (option == "-light-less") {
            s_options.lightLess = value;
        } else if (option == "-light") {
            s_options.light = static_cast<uint32_t>(std::max(atoi(value), 0));
        } else if (option == "-layers") {
            s_options.layers = value;
        } else if (option == "-sizes") {
            s_options.sizes = value;
        } else if (option == "-chunks") {
            s_options.chunks = atoi(value);
        } else if (option == "-fly") {
            s_options.hasFly = sscanf(value, "%f,%f", &s_options.fly[0], &s_options.fly[1]) == 2;
        } else if (option == "-player") {
            C3Vector feet;
            float facing = 0.0f;

            if (sscanf(value, "%f,%f,%f,%f", &feet.x, &feet.y, &feet.z, &facing) == 4) {
                PlayerLamp::StandAt(feet, facing * DEG_TO_RAD);
            }
        } else if (option == "-bearer") {
            EntitiesBearLamp(atoi(value) == 1 ? LampBearer::First : LampBearer::Beside);
        } else if (option == "-ground") {
            s_options.ground = static_cast<float>(atof(value));
        } else if (option == "-queries") {
            s_options.queries = static_cast<uint32_t>(atoi(value));
        } else if (option == "-hits") {
            s_options.hits = static_cast<uint32_t>(atoi(value));
        } else if (option == "-seen") {
            s_options.seen = atoi(value) != 0;
        } else if (option == "-pictures") {
            s_options.pictures = static_cast<uint32_t>(std::max(atoi(value), 1));
        } else if (option == "-still") {
            s_options.still = atoi(value) != 0;
        } else if (option == "-players-buildings") {
            s_options.playersBuildings = atoi(value) != 0;
        } else if (option == "-players-models") {
            s_options.playersModels = atoi(value);
        } else if (option == "-players-particles") {
            s_options.playersParticles = atoi(value) != 0;
        } else if (option == "-fade-far") {
            s_options.fadeFar = std::clamp(static_cast<float>(atof(value)), 0.0f, 1.0f);
        } else if (option == "-fade") {
            s_options.fade = std::clamp(static_cast<float>(atof(value)), 0.0f, 1.0f);
        } else if (option == "-own-ground") {
            s_options.ownGround = atoi(value) != 0;
        } else if (option == "-decals") {
            s_options.decals = atoi(value);
        } else if (option == "-formula") {
            s_options.formula = static_cast<uint32_t>(std::max(atoi(value), 1));
        } else if (option == "-shadows") {
            s_options.shadows = atoi(value);
        } else if (option == "-textures") {
            s_options.textures = atoi(value);
        } else if (option == "-particles") {
            s_options.particles = atoi(value);
        } else if (option == "-plain") {
            s_options.plain = static_cast<uint32_t>(std::max(atoi(value), 0));
        } else if (option == "-device") {
            s_options.device = atoi(value);
        } else if (option == "-materials") {
            s_options.materials = atoi(value);
        } else if (option == "-model-loads" || option == "-model-loads-end") {
            s_options.modelLoads = value;
            s_options.modelLoadsEnd = option == "-model-loads-end";
        } else if (option == "-model-poses") {
            s_options.modelPoses = static_cast<uint32_t>(std::max(atoi(value), 0));
        } else if (option == "-groups") {
            s_options.groups = static_cast<uint32_t>(std::max(atoi(value), 0));
        } else if (option == "-move" && sscanf(value, "%f,%f,%f,%f", &s_options.move[0], &s_options.move[1], &s_options.move[2], &s_options.move[3]) == 4) {
            continue;
        } else if (option == "-turn-pictures") {
            s_options.turnPictures = static_cast<uint32_t>(atoi(value));
        } else if (option == "-turn" && strchr(value, '=')) {
            s_options.turns.emplace_back(value);
            s_options.turns.back()[strchr(value, '=') - value] = ' ';
        } else if (option == "-early" && strchr(value, '=')) {
            s_options.earlyTurns.emplace_back(value);
            s_options.earlyTurns.back()[strchr(value, '=') - value] = ' ';
        } else if (option == "-cvar" && strchr(value, '=')) {
            s_options.cvars.push_back(value);
        } else {
            return Usage();
        }
    }

    if (s_options.data.empty()) {
        return Usage();
    }

    if (!LoadScenes()) {
        return EXIT_ARGUMENTS;
    }

    s_options.run = FullPath(s_options.run);
    s_options.out = s_options.out.empty() ? s_options.run : FullPath(s_options.out);
    // The engine wants the folder that holds Data.
    s_options.data = FullPath(s_options.data + "\\..");
    CreateDirectoryA(s_options.run.c_str(), nullptr);
    CreateDirectoryA(s_options.out.c_str(), nullptr);

    if (!SetCurrentDirectoryA(s_options.run.c_str()) || !WriteConfig()) {
        printf("could not write in %s\n", s_options.run.c_str());
        return EXIT_ARGUMENTS;
    }

    s_results = fopen((s_options.out + "\\results-" + DEVICE_NAME + ".csv").c_str(), "w");

    if (s_results) {
        fputs("scene,api,size,frames,average_ms,median_ms,p99_ms,main_thread_ms,present_ms,draws,primitives,load_s,creatures,creatures_drawn,creatures_culled,gpu_ms,sleep_ms\n", s_results);
        fflush(s_results);
    }

    s_measureEvent = CreateEventA(nullptr, TRUE, FALSE, ("RenderBench.Measure." + std::to_string(GetCurrentProcessId())).c_str());
    SetDeadline();
    CloseHandle(CreateThread(nullptr, 0, WatchDeadline, nullptr, 0, nullptr));
    const int result = RunEngine();

    if (s_results) {
        fclose(s_results);
    }

    return result;
}

// ---- Entry point, as the client's (game/app/win64/WinMain.cpp): Storm before the C runtime, the engine on a fiber
// with an 8 MB stack and the client's floating point state.

extern "C" int mainCRTStartup();

extern "C" int start() {
    StormRtlInitialize();
    return mainCRTStartup();
}

struct MainFiber {
    LPVOID caller;
    int argc;
    char** argv;
    int result;
};

static void InvalidParameterHandler(const wchar_t* expression, const wchar_t* function, const wchar_t* file, unsigned int line, uintptr_t reserved) {
}

static VOID CALLBACK RunFiber(LPVOID parameter) {
    auto* fiber = static_cast<MainFiber*>(parameter);
    _set_invalid_parameter_handler(InvalidParameterHandler);
    _clearfp();
    _control87(0x9001F & ~(_MCW_PC | _MCW_IC), _MCW_DN | _MCW_EM | _MCW_RC);
    fiber->result = Run(fiber->argc, fiber->argv);
    SwitchToFiber(fiber->caller);
}

int main() {
    MainFiber fiber = { ConvertThreadToFiber(nullptr), __argc, __argv, EXIT_START };
    LPVOID engine = fiber.caller ? CreateFiberEx(0, 0x800000, 0, RunFiber, &fiber) : nullptr;

    if (engine) {
        SwitchToFiber(engine);
    }

    fflush(nullptr);
    // Storm ends the process with its own exit code once it is destroyed: 0 unless it is told.
    StormExit(fiber.result);
}
