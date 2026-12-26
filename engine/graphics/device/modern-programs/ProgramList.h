#pragma once

// Every program the library can ever name, so that a caller translates them all before the first picture, and the options
// each of them is translated with. Nothing here opens a file or knows a graphics device.
//
// The list is made by asking the functions that choose: ChooseGroundPrograms, ChooseFarGroundPrograms, ChooseBuildingPrograms,
// ChooseModelPrograms, ChooseDecalPrograms, ChooseSunCasterPrograms, PlanOcclusion, ShadowMaskPrograms, LightImagePrograms,
// NameMotionPrograms, PlanFog, FogScreenPrograms, SkyPrograms, ChooseGrassPrograms, PlanGrassLamps, ChooseWater, PlanSmoothing
// and ChooseBending, over their inputs. So it holds nothing they cannot give.
//
// The first call of any function here asks them once, about 5 ms on a fast processor, and other threads that call meanwhile
// wait for it. The first call with a set of choices then makes its list; both are kept, and every later call only looks its
// list up. A client asks for the list once when it starts, so that this time never falls in its first draw.

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Grass.h"
#include "engine/graphics/device/modern-programs/Translate.h"

namespace ModernPrograms {

/// What a client chooses once, for all its programs.
struct ListChoices {
    /// How a vertex or a pixel program finds its record. A program of another stage cannot find it by draw, and Translate
    /// refuses it so: with NumberedByDraw the files of the other stages, compute among them, are listed as Numbered. The
    /// options the list gives hold the form to translate with, whatever the stage.
    RecordForm form = RecordForm::NumberedByDraw;
    /// The vertex programs that read bones read them apart (TranslateOptions::bonesApart).
    bool bonesApart = false;
    /// Where the second step of the lamps of the grass finds the lamps in set 1, the cells being at the next binding: for a
    /// caller whose set has something else at the usual two, 22 to have them where the colours read them (Scene.h). From
    /// GRASS_LAMPS_BINDING to VERTEX_RECORDS_BINDING - 2: with another, Translate refuses that program.
    uint32_t grassLampsBinding = GRASS_LAMPS_BINDING;

    bool operator==(const ListChoices&) const = default;
};

/// A file of programs, and a set of options its programs are translated with.
struct ContainerUse {
    /// As in ProgramName: no folder, no extension. Capitals are those the library writes; the files do not tell them apart.
    std::string_view container;
    Stage stage = Stage::Unknown;
    TranslateOptions options;

    bool operator==(const ContainerUse&) const = default;
};

/**
 * Every file a function of the library can name, once for each set of options some of its programs need: a file whose vertex
 * programs read bones in some entries only comes twice with ListChoices::bonesApart, once plain and once with the bones apart.
 *
 * The same list in the same order in every run and on every machine. It is never freed: a thread still running while the
 * program ends may read it. May be called from any thread at the same time.
 */
std::span<const ContainerUse> ListContainers(const ListChoices& choices);

/**
 * Every set of options the programs of a file are translated with, for a caller that goes over the files by itself. All of
 * them are here, the plain set of the caller's choices among them when it is one: the caller translates each program of the
 * file with each set given and adds none of its own. For a file of the list they are the options of its lines, in the order
 * of the list, so the plain set is missing where every listed program of the file reads bones apart. A file the library does
 * not name has the plain set alone.
 *
 * ListContainers, ListOptions and this function read the same lines: they cannot say different things of a file.
 *
 * @param container  as in ProgramName: no folder, no extension; capitals do not count
 * @return one set at least, no set twice
 */
std::vector<TranslateOptions> ContainerOptions(const ListChoices& choices, std::string_view container, Stage stage);

/// A file of the list has at most this many sets of options.
constexpr uint32_t MAX_OPTIONS_OF_A_CONTAINER = 2;

/**
 * What ContainerOptions gives, in an array, for a caller that allocates nothing.
 *
 * @param container  as in ProgramName; capitals do not count
 * @return how many, 1 at least
 */
uint32_t ListOptions(const ListChoices& choices, std::string_view container, Stage stage, std::array<TranslateOptions, MAX_OPTIONS_OF_A_CONTAINER>& options);

/**
 * The options a program is translated with: those of the use of the list it belongs to. A draw asks this for each program
 * of its pair, so that what it binds is what was translated from the list.
 *
 * @return false, with the caller's choices alone in @p options, for a name that no function of the library gives
 */
bool OptionsOf(const ListChoices& choices, const ProgramName& program, TranslateOptions& options);

} // namespace ModernPrograms
