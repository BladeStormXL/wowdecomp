#include <cstdint>
#include "engine/graphics/device/gpu-resources/CGxTex.h"

CGxTex::CGxTex(EGxTexTarget target, uint32_t width, uint32_t height, uint32_t depth, EGxTexFormat format, EGxTexFormat dataFormat, CGxTexFlags flags, void* userArg, GxTexUserFunc userFunc, const char* name) {
    this->m_updateRect.minY = 0;
    this->m_updateRect.minX = 0;
    this->m_updateRect.maxY = height;
    this->m_updateRect.maxX = width;
    this->m_updatePlaneMin = -1;
    this->m_updatePlaneMax = -1;
    this->m_target = target;
    this->m_width = width;
    this->m_height = height;
    this->m_dataFormat = dataFormat;
    this->m_format = format;
    this->m_apiSpecificData = nullptr;
    this->m_apiSpecificData2 = nullptr;
    this->m_depth = depth;
    this->m_userFunc = userFunc;
    this->m_needsUpdate = 1;
    this->m_needsFlagUpdate = 1;
    this->m_needsCreation = 1;
    this->m_userArg = userArg;
    this->m_char5D = 1;
    this->m_flags = flags;
    this->m_writtenFrame = -1;
    this->m_number = 0;
    this->m_numberChanged = false;
    this->m_droppedLevels = 0;
    this->m_lastUsed = 0;
}

CGxTex::~CGxTex() = default;
