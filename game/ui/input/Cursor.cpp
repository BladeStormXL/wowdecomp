#include "game/ui/input/Cursor.h"
#include <cstring>
#include "engine/graphics/images/Types.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ui/framework/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/items/Item_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/data/db/DBClient.h"
#include "game/ui/loot/LootFrame.h"

enum CURSORITEMTYPE : uint32_t {
    CURSOR_EMPTY = 0,
    CURSOR_ITEM = 1,
    CURSOR_MONEY = 2,
    CURSOR_SPELL = 3,
    // NUM_CURSOR_ITEM_TYPES = 4,
};

static const char* s_cursorNames[NUM_CURSOR_IMAGES] = {
    nullptr,
    "Point",
    "Cast",
    "Buy",
    "Attack",
    "Interact",
    "Speak",
    "Inspect",
    "Pickup",
    "Taxi",
    "Trainer",
    "Mine",
    "Skin",
    "GatherHerbs",
    "PickLock",
    "Mail",
    "LootAll",
    "Repair",
    "RepairNPC",
    "Item",
    "SkinHorde",
    "SkinAlliance",
    "Innkeeper",
    "Quest",
    "QuestRepeatable",
    "QuestTurnIn",
    "vehichleCursor",
    "UnablePoint",
    "UnableCast",
    "UnableBuy",
    "UnableAttack",
    "UnableInteract",
    "UnableSpeak",
    "UnableInspect",
    "UnablePickup",
    "UnableTaxi",
    "UnableTrainer",
    "UnableMine",
    "UnableSkin",
    "UnableGatherHerbs",
    "UnablePickLock",
    "UnableMail",
    "UnableLootAll",
    "UnableRepair",
    "UnableRepairNPC",
    "UnableItem",
    "UnableSkinHorde",
    "UnableSkinAlliance",
    "UnableInnkeeper",
    "UnableQuest",
    "UnableQuestRepeatable",
    "UnableQuestTurnIn",
    "UnablevehichleCursor",
    nullptr,
};

static char s_cursorFile[260];

static uint32_t s_cursorItemMipsHeight;

static uint32_t s_cursorItemMipsWidth;

static MipBits* s_cursorItemMips;

static CURSORITEMTYPE s_cursorItemType;

static CURSORMODE s_cursorResetMode;

static uint32_t s_cursorItem[1024];

static CURSORMODE s_cursorMode;

static uint32_t s_cursorImages[NUM_CURSOR_IMAGES][1024];

void CursorDropItem() {
    if (s_cursorItemType) {
        s_cursorItemType = CURSOR_EMPTY;
        UpdateCursor();
    }
}

CURSORMODE CursorGetResetMode() {
    return s_cursorResetMode;
}

void CursorSetResetMode(CURSORMODE mode) {
    s_cursorResetMode = mode;
}

int32_t CopyCursorImage(uint32_t* image, MipBits* mipImages, uint32_t width, uint32_t height) {
    if (mipImages) {
        if (width == 32) {
            if (height == 32) {
                memcpy(image, mipImages->mip[0], 4096);
                return 1;
            }
        } else if (width == 64 && height == 64) {
            const uint32_t* source = reinterpret_cast<const uint32_t*>(mipImages->mip[0]);

            for (uint32_t* row = image; row < image + 1024; row += 32) {
                const uint32_t* top = source;
                const uint32_t* bottom = source + 64;

                for (uint32_t* pixel = row; pixel < row + 32; pixel++) {
                    uint32_t redBlue = ((top[0] & 0xFF00FF) + (top[1] & 0xFF00FF) + (bottom[0] & 0xFF00FF) + (bottom[1] & 0xFF00FF) + 0x20002) >> 2;
                    uint32_t green = ((top[0] >> 2) & 0x3FC0) + ((top[1] >> 2) & 0x3FC0) + ((bottom[0] >> 2) & 0x3FC0) + ((bottom[1] >> 2) & 0x3FC0) + 0x80;
                    *pixel = (redBlue & 0xFFFF00FF) | (green & 0xFF00) | 0xFF000000;

                    top += 2;
                    bottom += 2;
                }

                source += 128;
            }

            return 1;
        }
    }

    memset(image, 0, 4096);
    return 0;
}

void UpdateCursor() {
    uint32_t* pixels = g_theGxDevicePtr->CursorLock();

    if (s_cursorItemType) {
        if (s_cursorItemMips) {
            memcpy(pixels, s_cursorImages[ITEM_CURSOR], 4096);
        } else {
            for (uint32_t i = 0; i < 1024; i++) {
                uint32_t pixel = s_cursorImages[ITEM_CURSOR][i];

                if (!(pixel & 0xFF000000)) {
                    pixel = s_cursorItem[i];
                }

                pixels[i] = pixel;
            }
        }
    } else {
        memcpy(pixels, s_cursorImages[s_cursorMode], 4096);
    }

    g_theGxDevicePtr->CursorUnlock(0, 0);
}

void CursorInitialize() {
    s_cursorMode = POINT_CURSOR;
    s_cursorResetMode = POINT_CURSOR;
    s_cursorItemType = CURSOR_EMPTY;
    s_cursorItemMips = nullptr;
    s_cursorItemMipsWidth = 0;
    s_cursorItemMipsHeight = 0;

    for (uint32_t i = 0; i < NUM_CURSOR_IMAGES; i++) {
        MipBits* images = nullptr;
        uint32_t width;
        uint32_t height;
        PIXEL_FORMAT format;

        if (s_cursorNames[i]) {
            char fileName[260];
            SStrPrintf(fileName, sizeof(fileName), "Interface\\Cursor\\%s.blp", s_cursorNames[i]);

            width = 0;
            height = 0;
            format = PIXEL_ARGB8888;
            images = TextureLoadImage(fileName, &width, &height, &format, nullptr, nullptr, nullptr, 0);
        }

        if (images) {
            CopyCursorImage(s_cursorImages[i], images, width, height);
            TextureFreeMippedImg(images, format, width, height);
        } else {
            memset(s_cursorImages[i], 0, sizeof(s_cursorImages[i]));
        }
    }

    s_cursorFile[0] = '\0';
    UpdateCursor();
}

CURSORMODE CursorGetModeFromName(const char* name) {
    for (uint32_t i = POINT_CURSOR; i < NUM_CURSOR_MODES; i++) {
        if (!SStrCmpI(name, s_cursorNames[i], STORM_MAX_STR)) {
            return static_cast<CURSORMODE>(i);
        }
    }

    return NO_CURSOR;
}

void CursorSetMode(CURSORMODE mode) {
    if (mode != NUM_CURSOR_MODES && s_cursorMode != mode) {
        s_cursorMode = mode;
        UpdateCursor();
        FrameScript_SignalEvent(SCRIPT_EVENT_CURSOR_UPDATE, nullptr);
    }
}

void CursorGrabVirtualItem(int32_t displayId) {
    if (s_cursorItemMips) {
        TextureFreeMippedImg(s_cursorItemMips);
        s_cursorItemMips = nullptr;
        s_cursorItemMipsWidth = 0;
        s_cursorItemMipsHeight = 0;
    }

    if (displayId) {
        const char* path = ClientDBStringLookup(SLOOKUP_INVENTORYICONPATH);
        const char* separator = "\\";

        if (!*path) {
            separator = "";
        }

        char fileName[260];
        SStrPrintf(fileName, sizeof(fileName), "%s%s%s", path, separator, CGItem_C::GetInventoryArt(displayId));
        PIXEL_FORMAT format = PIXEL_ARGB8888;
        s_cursorItemMips = TextureLoadImage(fileName, &s_cursorItemMipsWidth, &s_cursorItemMipsHeight, &format, nullptr, nullptr, nullptr, 0);
    }

    s_cursorItemType = CURSOR_ITEM;
    CursorReleaseItemMips();
}

int32_t CursorSetFromName(const char* name) {
    int32_t result = !SStrCmpI(s_cursorFile, name, STORM_MAX_STR);
    BOOL changed = !result || s_cursorMode != NUM_CURSOR_MODES;

    if (!result) {
        uint32_t width = 0;
        uint32_t height = 0;
        PIXEL_FORMAT format = PIXEL_ARGB8888;
        MipBits* images = TextureLoadImage(name, &width, &height, &format, nullptr, nullptr, nullptr, 0);

        if (images) {
            if (CopyCursorImage(s_cursorImages[NUM_CURSOR_MODES], images, width, height)) {
                result = 1;
            }

            TextureFreeMippedImg(images, format, width, height);
        } else {
            memset(s_cursorImages[NUM_CURSOR_MODES], 0, sizeof(s_cursorImages[NUM_CURSOR_MODES]));
        }

        SStrCopy(s_cursorFile, name, sizeof(s_cursorFile));
    }

    if (changed) {
        s_cursorMode = NUM_CURSOR_MODES;
        UpdateCursor();
        FrameScript_SignalEvent(SCRIPT_EVENT_CURSOR_UPDATE, nullptr);
    }

    return result;
}

void CursorResetMode() {
    if (s_cursorResetMode != NUM_CURSOR_MODES && s_cursorMode != s_cursorResetMode) {
        s_cursorMode = s_cursorResetMode;
        UpdateCursor();
        FrameScript_SignalEvent(SCRIPT_EVENT_CURSOR_UPDATE, nullptr);
    }
}

void CursorReleaseItemMips() {
    MipBits* mips = s_cursorItemMips;

    if (!mips) {
        return;
    }

    if (s_cursorItemType) {
        CopyCursorImage(s_cursorItem, mips, s_cursorItemMipsWidth, s_cursorItemMipsHeight);
        TextureFreeMippedImg(mips);
    } else {
        TextureFreeMippedImg(s_cursorItemMips);
    }

    s_cursorItemMipsHeight = 0;
    s_cursorItemMipsWidth = 0;
    s_cursorItemMips = nullptr;
    UpdateCursor();
}

void CursorSetHeldItem(WOWGUID item) {
    if (s_cursorItemMips) {
        TextureFreeMippedImg(s_cursorItemMips);
        s_cursorItemMips = nullptr;
        s_cursorItemMipsWidth = 0;
        s_cursorItemMipsHeight = 0;
    }

    CGItem_C* itemObject = static_cast<CGItem_C*>(ClntObjMgrObjectPtr(item, TYPE_ITEM, __FILE__, __LINE__));

    if (itemObject) {
        const char* path = ClientDBStringLookup(SLOOKUP_INVENTORYICONPATH);
        const char* art = itemObject->GetInventoryArt();
        const char* separator = "\\";

        if (!path || !*path || !art || !*art) {
            separator = "";
        }

        char fileName[260];
        SStrPrintf(fileName, sizeof(fileName), "%s%s%s", path, separator, art);
        PIXEL_FORMAT format = PIXEL_ARGB8888;
        s_cursorItemMips = TextureLoadImage(fileName, &s_cursorItemMipsWidth, &s_cursorItemMipsHeight, &format, nullptr, nullptr, nullptr, 0);
    }

    s_cursorItemType = CURSOR_ITEM;
    CursorReleaseItemMips();
}

void CursorGrabMoney(uint32_t amount) {
    if (s_cursorItemMips) {
        TextureFreeMippedImg(s_cursorItemMips);
        s_cursorItemMips = nullptr;
        s_cursorItemMipsWidth = 0;
        s_cursorItemMipsHeight = 0;
    }

    char fileName[260];
    GetCurrencyIcon(amount, fileName, sizeof(fileName));
    PIXEL_FORMAT format = PIXEL_ARGB8888;
    s_cursorItemMips = TextureLoadImage(fileName, &s_cursorItemMipsWidth, &s_cursorItemMipsHeight, &format, nullptr, nullptr, nullptr, 0);
    s_cursorItemType = CURSOR_MONEY;
    CursorReleaseItemMips();
}

void CursorGrabSpell(const char* texture) {
    if (s_cursorItemMips) {
        TextureFreeMippedImg(s_cursorItemMips);
        s_cursorItemMips = nullptr;
        s_cursorItemMipsWidth = 0;
        s_cursorItemMipsHeight = 0;
    }

    if (texture) {
        PIXEL_FORMAT format = PIXEL_ARGB8888;
        s_cursorItemMips = TextureLoadImage(texture, &s_cursorItemMipsWidth, &s_cursorItemMipsHeight, &format, nullptr, nullptr, nullptr, 0);
    }

    s_cursorItemType = CURSOR_SPELL;
    CursorReleaseItemMips();
}

void CursorDestroy() {
    if (!s_cursorItemMips) {
        return;
    }

    TextureFreeMippedImg(s_cursorItemMips);
    s_cursorItemMips = nullptr;
    s_cursorItemMipsWidth = 0;
    s_cursorItemMipsHeight = 0;
}
