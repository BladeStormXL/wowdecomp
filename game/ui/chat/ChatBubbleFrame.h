#ifndef WOW_SOURCE_UI_CHATBUBBLEFRAME_H
#define WOW_SOURCE_UI_CHATBUBBLEFRAME_H

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "game/entities/objects/WGUID.h"

class CGUnit_C;
class CGWorldFrame;
class CImVector;
class CSimpleFontString;

class CGChatBubbleFrame : public TSLinkedNode<CGChatBubbleFrame>, public CSimpleFrame {
    public:
    enum BUBBLE_FLAGS : int32_t {
        FLAG_FADING_IN = 0x1,
        FLAG_FADING_OUT = 0x2,
        FLAG_REMOVE_AFTER_FADE = 0x4,
        FLAG_NEEDS_SORT = 0x8,
        FLAG_FADE_MASK = 0x3,
        FLAG_FADE_IN_BLOCK_MASK = 0x5,
    };

    static CDataAllocator s_chatBubbleHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_chatBubbleHeap.BytesPerData());
        return s_chatBubbleHeap.GetData(0, typeid(CGChatBubbleFrame).name(), SLOG_OBJECT);
    }

    static void operator delete(void* ptr);
    static void ClearAll();
    static CGChatBubbleFrame* GetNewChatBubble(CSimpleFrame* parent);
    static void OnWorldRender(CGWorldFrame* worldFrame);
    static void OnWorldLayerUpdate();
    static void InitializeGame();
    static void Remove(CGChatBubbleFrame* bubble);
    static void ShutdownGame();

    CSimpleFontString* m_fontString;
    uint32_t m_bubbleFlags;
    float m_screenX;
    float m_screenY;
    float m_screenDepth;
    C3Vector m_worldPosition;
    uint32_t m_showTime;
    uint32_t m_fadeStart;
    int32_t m_duration;
    WOWGUID m_unit;
    float m_height;
    uint8_t m_positionValid;

    ~CGChatBubbleFrame() override;

    CGChatBubbleFrame(CSimpleFrame* parent);
    void FadeIn();
    void FadeOut(bool remove);
    void Initialize(const WOWGUID& unit, const char* text, const CImVector& color);
    void Render(CGWorldFrame* worldFrame);
    bool Update(CGUnit_C* player, CGUnit_C* unit);
};

#endif
