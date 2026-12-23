#ifndef ENGINE_SOURCE_FRAME_CSIMPLEEDITBOX_H
#define ENGINE_SOURCE_FRAME_CSIMPLEEDITBOX_H

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/regions/CSimpleFontedFrame.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/storm/stpl.h"
#include "engine/math/geometry/CRect.h"

enum EDITBOX_FLAGS : uint32_t {
    EDITBOX_AUTO_FOCUS = 0x1,
    EDITBOX_MULTILINE = 0x2,
    EDITBOX_NUMERIC = 0x4,
    EDITBOX_PASSWORD = 0x8,
    EDITBOX_ALT_ARROW_KEY_MODE = 0x10,
    EDITBOX_COUNT_INVISIBLE_LETTERS = 0x20,
};

class CEvent;
class CSimpleFontString;
class CSimpleMessageFrame;
class CSimpleTexture;

class CSimpleEditBox : public CSimpleFrame, public CSimpleFontedFrame {
    public:
    // DIRTY_USER_INPUT is reconstructed from the native OnTextChanged userInput argument.
    enum DIRTY_BITS : uint32_t {
        DIRTY_NONE = 0,
        DIRTY_TEXT = 0x1,
        DIRTY_HIGHLIGHT = 0x2,
        DIRTY_CURSOR = 0x4,
        DIRTY_USER_INPUT = 0x8,
        DIRTY_TEXT_AND_CURSOR = 0x5,
        DIRTY_HIGHLIGHT_AND_CURSOR = 0x6,
        DIRTY_RENDER = 0x7,
    };

    struct EditHistory {
        char* m_text;
        const char* m_taint;

        EditHistory();
        EditHistory(const EditHistory& source);
        ~EditHistory();
    };

    class EventHandler {
        public:
        virtual void unk_0000() = 0;
        virtual void unk_0004() = 0;
        virtual void unk_0008() = 0;
        virtual void unk_000C() = 0;
        virtual void OnEvent(const CEvent& evt) = 0;
    };

    struct EventCallback {
        uint32_t m_id;
        CSimpleEditBox::EventHandler* m_handler;
    };

    static CDataAllocator s_simpleEditBoxHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleEditBoxHeap.BytesPerData());
        return s_simpleEditBoxHeap.GetData(0, typeid(CSimpleEditBox).name(), SLOG_OBJECT);
    }
    private:
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* const s_objectTypeName;
    static const char* const s_inputLanguageNames[4];

    public:
    static CSimpleEditBox* GetCurrentFocus() { return s_currentFocus; } // (inferred)

    static void operator delete(void* ptr);
    static void ClearKeyboardFocus(CSimpleEditBox* editBox, bool runScript);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);
    static void SetKeyboardFocus(CSimpleEditBox* editBox);

    private:
    uint32_t m_editBoxFlags;

    public:
    uint32_t m_dirtyBits;
    const char* m_textTaint;
    CSimpleFontedFrameFont* m_font;
    CSimpleFontString* m_string; // Rendered text region; the byte buffer is m_text.
    char* m_text;
    private:
    uint32_t* m_textInfo;

    public:
    char* m_textHidden;
    int32_t m_textLength;
    int32_t m_textLengthMax; // Maximum text bytes excluding the terminator; -1 disables the byte limit.
    int32_t m_textLettersMax; // Character-count limit; zero disables it. Counting follows edit-box flags.
    uint32_t m_textSize;
    private:
    int32_t m_visiblePos; // Byte offset of the visible substring.
    int32_t m_visibleLen; // Byte length of the visible substring.

    public:
    CSimpleTexture* m_highlight[3]; // First-line, middle-line and last-line selection textures.
    int32_t m_highlightLeft;
    int32_t m_highlightRight;
    int32_t m_highlightDrag;
    CSimpleTexture* m_cursor;
    private:
    int32_t m_cursorPos;

    public:
    float m_cursorBlinkSpeed;
    float m_blinkElapsedTime;
    TSGrowableArray<uint32_t> m_visibleLines;
    int32_t m_historyLines;
    int32_t m_historyIndex;
    TSFixedArray<CSimpleEditBox::EditHistory> m_history;
    CSimpleEditBox::EventCallback m_enterPressedCallback;
    CSimpleEditBox::EventCallback m_escapePressedCallback;
    CSimpleEditBox::EventCallback m_spacePressedCallback;
    CSimpleEditBox::EventCallback m_tabPressedCallback;
    CSimpleEditBox::EventCallback m_textChangedCallback;
    CSimpleEditBox::EventCallback m_textSetCallback;
    int32_t m_imeComposition;
    int32_t m_inputLanguage;
    CSimpleTexture* m_clauseHighlight;
    int32_t m_clauseStart;
    int32_t m_clauseEnd;
    CSimpleMessageFrame* m_candidatesFrame;
    CSimpleTexture* m_candidateHighlight;
    CRect m_textInsets;
    FrameScript_Object::ScriptIx m_onEnterPressed;
    FrameScript_Object::ScriptIx m_onEscapePressed;
    FrameScript_Object::ScriptIx m_onSpacePressed;
    FrameScript_Object::ScriptIx m_onTabPressed;
    FrameScript_Object::ScriptIx m_onTextChanged;
    FrameScript_Object::ScriptIx m_onTextSet;
    FrameScript_Object::ScriptIx m_onCursorChanged;
    FrameScript_Object::ScriptIx m_onInputLanguageChanged;
    FrameScript_Object::ScriptIx m_onEditFocusGained;
    FrameScript_Object::ScriptIx m_onEditFocusLost;
    FrameScript_Object::ScriptIx m_onCharComposition;

    virtual ~CSimpleEditBox();
    virtual int32_t GetScriptMetaTable();
    virtual FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data);
    virtual bool IsA(int32_t type);
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();
    virtual void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse);
    virtual void OnLayerShow();
    virtual void OnLayerHide();
    virtual void OnLayerUpdate(float elapsedSec);
    virtual int32_t OnLayerTrackUpdate(const CMouseEvent& evt);
    virtual void OnFrameSizeChanged(float w, float h);
    virtual int32_t OnLayerIme(const CImeEvent& evt);
    virtual int32_t OnLayerKeyDownRepeat(const CKeyEvent& evt);
    virtual int32_t OnLayerChar(const CCharEvent& evt);
    virtual int32_t OnLayerKeyDown(const CKeyEvent& evt);
    virtual int32_t OnLayerKeyUp(const CKeyEvent& evt);
    virtual int32_t OnLayerMouseDown(const CMouseEvent& evt, const char* btn);
    virtual int32_t OnLayerMouseUp(const CMouseEvent& evt, const char* btn);
    virtual void LoadXML(XMLNode* node, CStatus* status);
    virtual void FontUpdated(CSimpleFontedFrameFont* font, int32_t flags);

    CSimpleEditBox(CSimpleFrame* parent);
    void AddHistoryLine(const char* text, const char* taint);
    void ClearHistory();
    void DisableIME();
    const char* GetInputLanguageString();
    int32_t GetLenToNum(int32_t offset, int32_t amount);
    void GetEditTextInsets(float& left, float& right, float& top, float& bottom);
    void HighlightText(int32_t left, int32_t right);
    void Insert(const char* text, const char* taint, int32_t runScripts, int32_t highlight, int32_t script);
    void Insert(uint32_t utf16);
    void MoveToLineEnd(int32_t highlight);
    void MoveToLineStart(int32_t highlight);
    void OnFocusChange(bool focus, bool runScript);
    void RunOnCharCompositionScript(const char* text);
    void RunOnCursorChangedScript(float x, float y, float width, float height);
    void RunOnEnterPressedScript();
    void RunOnEscapePressedScript();
    void RunOnSpacePressedScript();
    void RunOnTabPressedScript();
    void RunOnTextChangedScript();
    void RunOnTextSetScript(const char* taint);
    void SetAltArrowKeyMode(BOOL enable);
    void SetAutoFocus(BOOL enabled);
    void SetCountInvisibleLetters(BOOL enable);
    void SetCursorPosition(int32_t position);
    void SetEditTextInsets(float right, float left, float top, float bottom);
    void SetHistoryLines(int32_t numLines);
    void SetMultiLine(BOOL enabled);
    void SetNumeric(BOOL enable);
    bool HasEditBoxFlag(EDITBOX_FLAGS flag) const { return (this->m_editBoxFlags & flag) != 0; } // (inferred)
    bool IsMultiLine() const { return this->HasEditBoxFlag(EDITBOX_FLAGS::EDITBOX_MULTILINE); }
    bool IsPassword() const { return this->HasEditBoxFlag(EDITBOX_FLAGS::EDITBOX_PASSWORD); }
    int32_t GetCursorPosition() const { return this->m_cursorPos; } // (inferred)
    void SetPassword(BOOL enable);
    void SetText(const char* text, const char* taint);
    void ToggleInputLanguage();
    void UpdateDirtyBits();

    protected:
    void BackwardHistory();
    int32_t ConvertCoordinateToIndex(float x, float y, int32_t& position);
    void CopyToClipboard();
    void CreateCandidatesFrame();
    void CreateClauseHighlight();
    void Delete(int32_t count, int32_t script);
    void DeleteBackward(int32_t script);
    void DeleteBackwardWord(int32_t script);
    void DeleteForward(int32_t script);
    void DeleteForwardWord(int32_t script);
    void DeleteHighlight(int32_t script);
    void DeleteSubstring(int32_t left, int32_t right, int32_t script);
    void DeleteToEnd(int32_t script);
    void DeleteToStart(int32_t script);
    void ExtendHighlight(int32_t distance);
    void ForwardHistory();
    int32_t GetNumToLen(int32_t offset, int32_t amount, bool checkHyperLink);
    void GrowText(int32_t size);
    void MakeTextVisible(int32_t position, float offset, float stringWidth);
    void Move(int32_t distance, int32_t highlight);
    void MoveBackward(int32_t highlight);
    void MoveBackwardWord(int32_t highlight);
    void MoveForward(int32_t highlight);
    void MoveForwardWord(int32_t highlight);
    void MoveLine(int32_t count, int32_t highlight);
    void MoveToEnd(int32_t highlight);
    void MoveToStart(int32_t highlight);
    void PasteFromClipboard();
    int32_t PopulateCandidates(uint32_t listMask);
    void UpdateClauseInfo();
    void UpdateHighlightArea(CSimpleRegion* area, int32_t left, int32_t right);
    void UpdateLanguageIndicator();
    void UpdateSizes();
    void UpdateTextInfo();
    void UpdateVisibleCursor();
    void UpdateVisibleHighlight();
    void UpdateVisibleText();
    static CSimpleEditBox* s_currentFocus;
};

#endif
