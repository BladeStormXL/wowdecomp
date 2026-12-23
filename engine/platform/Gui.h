#ifndef ENGINE_SOURCE_OS_GUI_H
#define ENGINE_SOURCE_OS_GUI_H

#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "engine/math/C2iVector.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CiRect.h"

enum : int32_t {
    OSGUI_MESSAGE_STYLE_OK = 0,
    OSGUI_MESSAGE_STYLE_OKCANCEL = 1,
    OSGUI_MESSAGE_STYLE_YESNO = 2,
    OSGUI_MESSAGE_STYLE_YESNOCANCEL = 3,
};

enum : int32_t {
    OSGUI_MESSAGE_RESULT_YESOK = 0,
    OSGUI_MESSAGE_RESULT_NO = 1,
    OSGUI_MESSAGE_RESULT_CANCEL = 2,
};

enum : int32_t {
    OSGUI_KEY_CONTROL = 0,
    OSGUI_KEY_SHIFT = 1,
    OSGUI_KEY_ALT = 2,
    OSGUI_NUM_MOD_KEYS = 3,
};

enum : int32_t {
    OSGUI_WINDOW_TYPE_GX = 0,
    OSGUI_WINDOW_TYPE_ACTIVE = 1,
    OSGUI_WINDOW_TYPE_FRONT = 2,
    NUM_OSGUI_WINDOW_TYPES = 3,
};

enum : uint32_t {
    OSGUI_FILTER_LETTERS = 0x1,
    OSGUI_FILTER_DIGITS = 0x2,
    OSGUI_FILTER_SIGN = 0x4,
    OSGUI_FILTER_DECIMAL_POINT = 0x8,
    OSGUI_FILTER_SPACE = 0x10,
    OSGUI_FILTER_UNDERSCORE = 0x20,
    OSGUI_FILTER_PRINTABLE_ASCII = 0x40,
};

typedef void* OsGuiHandle;
typedef void* OsGuiTreeItem;

class COsDialog;
class COsMenu;
class COsTreeView;

struct OsGuiCallbackParams {
    /* 0000 */ int32_t type;
    /* 0004 */ int32_t subType;
    /* 0008 */ int32_t code;
    /* 000C */ void* user;
};

typedef void (*OsGuiCallback)(const OsGuiCallbackParams& params);

struct OsGuiCallbackInfo {
    /* 0000 */ OsGuiCallback function; // Preserve the current callback calling convention.
    /* 0004 */ void* userParam;
};

struct OsGuiTVDDInfo {
    /* 0000 */ COsTreeView* treeView;
    /* 0004 */ int32_t action;
    /* 0008 */ OsGuiTreeItem dragItem;
    /* 000C */ OsGuiTreeItem targItem;
    /* 0010 */ int32_t targX;
    /* 0014 */ int32_t targY;
};

struct OsGuiTreeItemParams {
    /* 0000 */ int32_t used;
    /* 0004 */ CImVector color;
    /* 0008 */ void* user;
};

class COsControl {
    public:
    // m_type; named from the Win32 window class at that index in the control
    // class name table (0x00B1D350). Values whose class is shared by several
    // types (BUTTON, STATIC) are not listed.
    enum TYPE : int32_t {
        // 0.5.3 OsGui constructors pass the remaining values: COsButton 0, COsImageButton 1, COsStaticText 2,
        // COsStaticImage 3, COsCheckbox 7, COsTextButton 11, COsStaticBox 12, COsRadioButton 14, COsDivider 19.
        TYPE_BUTTON = 0,
        TYPE_IMAGE_BUTTON = 1,
        TYPE_STATIC_TEXT = 2,
        TYPE_STATIC_IMAGE = 3,
        TYPE_EDIT_BOX = 4, // EDIT
        TYPE_COMBO_BOX = 5, // COMBOBOX
        TYPE_LIST_BOX = 6, // LISTBOX
        TYPE_CHECKBOX = 7,
        TYPE_PROGRESS_BAR = 8, // msctls_progress32
        TYPE_TRACK_BAR = 9, // msctls_trackbar32
        TYPE_TREE_VIEW = 10, // SysTreeView32
        TYPE_TEXT_BUTTON = 11,
        TYPE_STATIC_BOX = 12,
        TYPE_UP_DOWN = 13, // msctls_updown32
        TYPE_RADIO_BUTTON = 14,
        TYPE_TAB_CONTROL = 15, // SysTabControl32
        TYPE_LIST_VIEW = 16, // SysListView32
        TYPE_TOOLBAR = 17, // ToolbarWindow32
        TYPE_SCROLL_BAR = 18, // SCROLLBAR
        TYPE_DIVIDER = 19,
    };

    /* 0004 */ uint32_t mFlags;
    /* 0008 */ COsDialog* mDialog;
    /* 000C */ int16_t mID;
    /* 0010 */ int32_t mType; // TYPE
    /* 0014 */ OsGuiHandle mHandle;
    /* 0018 */ OsGuiCallback mCallback;
    /* 001C */ void* mCallbackParam;
    /* 0020 */ COsMenu* mContextMenu;
    /* 0024 */ int32_t mContextMenuEnabled;
    /* 0028 */ int32_t mRedrawLevel;

    virtual ~COsControl();
    virtual void OnDestroy();
    virtual int32_t OnEvent(int32_t itemId, int32_t notifyCode, int32_t code);
    virtual int32_t OnDraw(void* dc, uint32_t state, CiRect& rect);
    virtual void* OnSetColors(void* dc);
    virtual int32_t OnReturn();
    virtual int32_t OnEscape();
    virtual int32_t OnMouseDown();
    virtual int32_t OnMouseUp();
    virtual void OnMouseMove(int32_t x, int32_t y);
    virtual void OnSizeChange();
    virtual void OnTextChange();
    virtual int32_t OnNotify(int32_t code, void* data);
    virtual int32_t OnCommand(int32_t code);
    virtual int32_t OnScroll(int32_t code);
    virtual int32_t OnMouseWheel(int32_t delta);
    virtual int32_t OnContextMenu(int32_t x, int32_t y);
    virtual int32_t IsHandleFromControl(OsGuiHandle handle);
    virtual int32_t CanDoClipboardAction(int32_t action);
    virtual int32_t DoClipboardAction(int32_t action);
    virtual void SetValue(int32_t value);
    virtual int32_t GetValue();

    protected:
    int32_t SendEvent(int32_t inEvent, int32_t inCode);
};

class COsEditBox : public COsControl {
    public:
    /* 002C */ int32_t mFiltersEnabled;
    /* 0030 */ uint32_t mFilters;
    /* 0034 */ int32_t mSelSize;

    BOOL IsCharacterAllowed(char inChar);

};

class COsTreeView : public COsControl {
    public:
    /* 002C */ void* mImages;
    /* 0030 */ TSGrowableArray<int32_t> mUnusedImageIDs;
    /* 0040 */ int32_t mDragging;
    /* 0044 */ OsGuiTVDDInfo mDragInfo;
    /* 005C */ void* mDragImage;
    /* 0060 */ int32_t (*m_dragHandler)(const OsGuiTVDDInfo& info, void* param);
    /* 0064 */ void* mDragHandlerParam;
    /* 0068 */ int32_t (*m_canEditFunc)(OsGuiTreeItem item, void* param);
    /* 006C */ void* mCanEditParam;
    /* 0070 */ void (*m_expandFunc)(OsGuiTreeItem item, void* param);
    /* 0074 */ void* mExpandParam;
    /* 0078 */ int32_t mTextLimit;
    /* 007C */ int32_t mFiltersEnabled;
    /* 0080 */ uint32_t mFilters;
    /* 0084 */ TSGrowableArray<OsGuiTreeItemParams> mItemParams;

    BOOL IsCharacterAllowed(char inChar);

    protected:
    OsGuiHandle GetEditControl();
};

class COsTabControl : public COsControl {
    public:
    int32_t GetNumItems();
    int32_t OnControlTab();

};

class COsDialog {
    public:
    /* 0004 */ OsGuiHandle mHandle;
    /* 0008 */ void* mTooltips;
    /* 000C */ OsGuiCallbackInfo mCallbackInfo;
    /* 0014 */ TSGrowableArray<COsControl*> mControls;
    /* 0024 */ COsControl* mCancelButton;
    /* 0028 */ int32_t mTrackMouse;
    /* 002C */ int32_t mMouseInside;
    /* 0030 */ BOOL mNeedNewTrack;
    /* 0034 */ int32_t mTooltipsEnabled;
    /* 0038 */ int32_t mContextMenuEnabled;
    /* 003C */ COsMenu* mContextMenu;
    /* 0040 */ uint32_t mFlags;
    /* 0044 */ TSGrowableArray<OsGuiHandle> mDisabledWindows;
    /* 0054 */ C2iVector mMinSize;

    virtual void SetSize(int32_t width, int32_t height);

    COsControl* FindControl(OsGuiHandle handle);
    OsGuiHandle GetParentWindow();
    BOOL HasFlag(uint32_t flag);
    BOOL IsInFront();
    int32_t OnCancel();
    int32_t OnControlTab();
    int32_t OnEvent(int32_t itemId, int32_t notifyCode, int32_t code);
    int32_t ProcessMessage(void* message);

};

class COsMenuBar {
    public:
    /* 0000 */ TSGrowableArray<COsMenu*> mMenus;
    /* 0010 */ OsGuiHandle mWindowHandle;
    /* 0014 */ void* mMenuBarHandle;
    /* 0018 */ void* mAccelerators;

};

void OsGuiBeep();
OsGuiHandle OsGuiGetWindow(int32_t type);
int32_t OsGuiIsModifierKeyDown(int32_t inKey);
int32_t OsGuiProcessMessage(void* message);
void OsGuiSetGxWindow(OsGuiHandle window);
int32_t OsGuiMessageBox(OsGuiHandle parentWindow, int32_t style, const char* message, const char* title);
void OsGuiSetWindowTitle(OsGuiHandle window, const char* title);

/**
 * Grows a client rectangle into the rectangle of its window, frame and title included. The frame is larger on a screen
 * that is scaled: it is the one of the screen the window is on, or of the main screen while there is no window.
 */
void OsGuiAdjustWindowRect(RECT& rect, uint32_t style, OsGuiHandle window);


#endif
