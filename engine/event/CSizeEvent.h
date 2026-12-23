#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/event/CEvent.h"
#include "engine/event/Types.h"

// Bases from the 0.5.3 types and the 12213 RTTI; the event data sits at 0x10.
class CSizeEvent : public CEvent, public EVENT_DATA_SIZE {
};
