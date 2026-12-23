#include "engine/graphics/device/vulkan/Notice.h"
#include <cstring>
#include <string>
#include <windows.h>
#include "engine/graphics/device/vulkan/Context.h"
#include "GameVersion.h"

namespace GxVk {

struct NoticeTexts {
    const wchar_t* noGpu;
    const wchar_t* deviceLost;
};

static const NoticeTexts s_english = {
    L"The game needs a graphics card and a driver that support Vulkan 1.3, and found none on this computer.\n\n"
    L"Update the driver of your graphics card, then start the game again. If this message comes back, the card is too old for"
    L" the game.\n\nDetails are in the file Logs\\gx.log.",
    L"The graphics card stopped answering or ran out of memory, and the game could not start it again. The game will close.\n\n"
    L"If this happens often, update the driver of your graphics card.\n\nDetails are in the file Logs\\gx.log.",
};

static const NoticeTexts s_french = {
    L"Le jeu a besoin d\u2019une carte graphique et d\u2019un pilote compatibles avec Vulkan 1.3, et n\u2019en a trouv\u00E9 aucun sur cet"
    L" ordinateur.\n\nMettez \u00E0 jour le pilote de votre carte graphique, puis relancez le jeu. Si ce message revient, la carte est"
    L" trop ancienne pour le jeu.\n\nLe fichier Logs\\gx.log donne les d\u00E9tails.",
    L"La carte graphique ne r\u00E9pond plus ou manque de m\u00E9moire, et le jeu n\u2019a pas pu la relancer. Le jeu va se fermer.\n\n"
    L"Si cela arrive souvent, mettez \u00E0 jour le pilote de votre carte graphique.\n\nLe fichier Logs\\gx.log donne les d\u00E9tails.",
};

static const NoticeTexts* s_texts = &s_english;

static void Show(const wchar_t* text) {
    const std::string name = CLIENT_NAME;
    MessageBoxW(nullptr, text, std::wstring(name.begin(), name.end()).c_str(), MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

bool CheckGpu(const char* locale) {
    s_texts = locale && !_stricmp(locale, "frFR") ? &s_french : &s_english;

    if (Context::Supported()) {
        return true;
    }

    Show(s_texts->noGpu);
    return false;
}

void ReportDeviceLost() {
    Show(s_texts->deviceLost);
}

} // namespace GxVk
