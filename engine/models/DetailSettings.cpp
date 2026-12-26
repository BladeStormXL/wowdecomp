#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>
#include "engine/base/Jobs.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/models/DetailLevels.h"

// The settings of DetailLevels.h in the console and in the file of the settings.

namespace DetailLevels {

namespace {

/// In the order of Settings; empty before Register.
std::vector<CVar*> s_cvars;

std::string Text(float value) {
    return std::to_string(static_cast<int32_t>(value));
}

/// A choice gives their values to its settings when the player changes it. As the client starts, Register does.
bool Choose(CVar*, const char* before, const char* text, void* number) {
    char* end = nullptr;
    const long level = text ? strtol(text, &end, 10) : -1;

    if (end == text || level < 0 || level > static_cast<long>(HIGHEST_LEVEL)) {
        ConsoleWriteA("The level is from 0 to %u.", DEFAULT_COLOR, HIGHEST_LEVEL);
        return false;
    }

    if (before && strtol(before, nullptr, 10) == level) {
        return true;
    }

    for (size_t i = 0; i < s_cvars.size(); i++) {
        if (const Setting& setting = Settings()[i]; setting.choice == static_cast<const Choice*>(number) - Choices().data()) {
            s_cvars[i]->Set(Text(ValueAt(setting, static_cast<uint32_t>(level))).c_str(), true, false, false, true);
        }
    }

    return true;
}

} // namespace

void Register() {
    s_cvars.clear();

    // Before the settings, whose defaults are those of its level: what the file of the settings has for one of them holds.
    std::vector<uint32_t> levels;

    for (const Choice& choice : Choices()) {
        const CVar* const cvar = CVar::Register(choice.name, choice.help, CVAR_FLAGS::CVAR_ARCHIVE, Text(HIGHEST_LEVEL).c_str(), Choose, CATEGORY_GRAPHICS, false, const_cast<Choice*>(&choice), false);
        levels.push_back(static_cast<uint32_t>(cvar->m_intValue));
    }

    for (const Setting& setting : Settings()) {
        s_cvars.push_back(CVar::Register(setting.name, setting.help, CVAR_FLAGS::CVAR_ARCHIVE, Text(ValueAt(setting, setting.choice == NO_CHOICE ? HIGHEST_LEVEL : levels[setting.choice])).c_str(), nullptr, CATEGORY_GRAPHICS, false, nullptr, false));
    }
}

const Values& Read() {
    JOBS_ASSERT_SERIAL();
    static Values s_values = Defaults();

    for (size_t i = 0; i < s_cvars.size(); i++) {
        if (const float value = s_cvars[i]->m_floatValue; std::isfinite(value)) {
            s_values.*Settings()[i].place = std::max(value, 0.0f);
        }
    }

    return s_values;
}

} // namespace DetailLevels
