#ifndef WOW_SOURCE_CONSOLE_CONSOLECLIENT_H
#define WOW_SOURCE_CONSOLE_CONSOLECLIENT_H

#include <cstddef>
#include <cstdint>
#include "engine/math/CImVector.h"
#include "engine/console/Types.h"
#include "engine/event/Types.h"
#include "engine/services/Types.h"
#include "engine/storm/stpl.h"

struct CGxString;
struct CONSOLELINE;

struct CONSOLELINE : public TSLinkedNode<CONSOLELINE> {
    uint8_t* buffer;
    uint32_t chars;
    uint32_t charsalloc;
    uint32_t inputpos;
    uint32_t inputstart;
    COLOR_T colorType;
    CGxString* fontPointer;

    ~CONSOLELINE();
};

extern int32_t s_active;
extern uint32_t s_baseTextFlags;
extern float s_charSpacing;
extern CImVector s_colorArray[NUM_COLORTYPES];
extern float s_consoleHeight;
extern float s_consoleLines;
extern float s_fontHeight;
extern char s_fontName[260];
extern TSList<CONSOLELINE, TSGetLink<CONSOLELINE> > s_linelist;
extern uint32_t s_NumLines;
extern char s_repeatBuffer[64];
extern uint32_t s_repeatCount;
extern HTEXTFONT s_textFont;

int32_t ConsoleGetActive();
int32_t ConsoleCommand_AppendLogToFile(const char* command, const char* arguments);
int32_t ConsoleCommand_BackGroundColor(const char* command, const char* arguments);
int32_t ConsoleCommand_BufferSize(const char* command, const char* arguments);
int32_t ConsoleCommand_CharSpacing(const char* command, const char* arguments);
int32_t ConsoleCommand_ClearConsole(const char* command, const char* arguments);
int32_t ConsoleCommand_CloseConsole(const char* command, const char* arguments);
int32_t ConsoleCommand_CurrentSettings(const char* command, const char* arguments);
int32_t ConsoleCommand_DefaultSettings(const char* command, const char* arguments);
int32_t ConsoleCommand_Font(const char* command, const char* arguments);
int32_t ConsoleCommand_FontColor(const char* command, const char* arguments);
int32_t ConsoleCommand_FontSize(const char* command, const char* arguments);
int32_t ConsoleCommand_HighLightColor(const char* command, const char* arguments);
int32_t ConsoleCommand_Proportional(const char* command, const char* arguments);
int32_t ConsoleCommand_RepeatHandler(const char* command, const char* arguments);
void ConsoleScreenDestroy();
void ConsoleScreenInitialize(const char* title);
void GenerateNodeString(CONSOLELINE* node);
const char* GetConsoleMessage();
void SetConsoleMessage(const char* message);

void SetConsoleKey(KEY key);

#endif
