#include "game/world/time/FrameTime.h"
#include "game/world/weather/MapWeather.h"
#include "game/world/World.h"

int32_t FrameTime::s_tickTimeFixed;

float FrameTime::s_tickTimeSec;

float FrameTime::s_curTimeSec;

uint32_t FrameTime::s_tickTimeMs;

uint32_t FrameTime::s_curTimeMs;

void FrameTime::Update(float elapsedSec, uint32_t time) {
    FrameTime::s_curTimeMs = time;
    FrameTime::s_tickTimeMs = static_cast<int32_t>(elapsedSec * 1000.0f);
    FrameTime::s_curTimeSec = static_cast<float>(FrameTime::s_curTimeMs) * 0.001f;
    FrameTime::s_tickTimeSec = elapsedSec;
    CWorld::s_elapsedTimeSec += elapsedSec;

    int32_t ticks = Weather::TimeToFixed(elapsedSec);
    CWorld::s_elapsedTicks += ticks;
    FrameTime::s_tickTimeFixed = ticks;
}
