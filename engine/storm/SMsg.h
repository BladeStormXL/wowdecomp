#pragma once

#include <windows.h>
#include "engine/storm/stpl.h"

struct WNDREC : TSLinkedNode<WNDREC> {
    HWND window;
};
