#ifndef ENGINE_SOURCE_FRAME_CSIMPLEMOVIEFRAME_H
#define ENGINE_SOURCE_FRAME_CSIMPLEMOVIEFRAME_H

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/sound/SoundEngine.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2iVector.h"

class CGxTex;
class CRenderBatch;
struct lua_State;

// CSimpleMovieFrame::m_layout, an index into the frame and texture tables;
// named from the video size OpenVideo maps to each value.
enum MOVIE_LAYOUT : uint32_t {
    MOVIE_LAYOUT_800 = 0, // 800 wide, other heights
    MOVIE_LAYOUT_1024 = 1, // 1024 wide, other heights
    MOVIE_LAYOUT_800X448 = 2,
    MOVIE_LAYOUT_1024X576 = 3,
    MOVIE_LAYOUT_800X342 = 4, // also 800x340
    MOVIE_LAYOUT_1024X436 = 5,
    NUM_MOVIE_LAYOUTS = 6,
};

struct MOVIECAPTION {
    uint32_t m_startTime;
    uint32_t m_endTime;
    char* m_text;
};

struct MOVIETEXTUREINFO {
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_offset;
    uint32_t m_stride;
};

struct MOVIETEXTUREDATA {
    const MOVIETEXTUREINFO* m_info;
    uint8_t* m_buffer;
};

struct MOVIETEXTURERECT {
    float m_left;
    float m_right;
    float m_top;
    float m_bottom;
};

struct MOVIEUPDATERECT {
    C2iVector m_min; // Lower texel corner, inclusive.
    C2iVector m_max; // Upper texel corner, exclusive.
};

class CSimpleMovieFrame : public CSimpleFrame {
    public:
    static CDataAllocator s_simpleMovieHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleMovieHeap.BytesPerData());
        return s_simpleMovieHeap.GetData(0, typeid(CSimpleMovieFrame).name(), SLOG_OBJECT);
    }
    static CSimpleMovieFrame* s_currentMovieFrame;
    static int32_t s_decoderCount;
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static void AudioDeviceChanged_Restart();
    static void AudioDeviceChanged_ShutDown();
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);
    static void RenderMovie(void* param);

    SESound m_sound;
    BOOL m_isPlaying;
    int32_t m_finished;
    int32_t m_subtitlesEnabled;
    int32_t m_audioRestart;
    char m_filename[256];
    int32_t m_volume;
    FrameScript_Object::ScriptIx m_onMovieFinished;
    FrameScript_Object::ScriptIx m_onMovieShowSubtitle;
    FrameScript_Object::ScriptIx m_onMovieHideSubtitle;
    int32_t m_decoder;
    float m_fps;
    C2iVector m_size; // Decoded frame width/height in pixels, from the AVI video format.
    int32_t m_frameCount;
    uint32_t m_layout; // MOVIE_LAYOUT
    CGxTex* m_textures[6];
    MOVIETEXTUREDATA m_textureData[6];
    uint8_t* m_frameBuffer;
    uint8_t* m_videoData;
    uint8_t* m_videoPos;
    uint32_t m_videoDataSize;
    uint8_t* m_audioData;
    uint32_t m_audioDataSize;
    uint32_t m_startTime;
    int32_t m_currentFrame;
    int32_t m_targetFrame;
    int32_t m_droppedFrames;
    int32_t m_frameOffset;
    uint32_t m_elapsedMs;
    TSGrowableArray<MOVIECAPTION> m_captions;
    int32_t m_currentCaption;

    virtual ~CSimpleMovieFrame();
    virtual int32_t GetScriptMetaTable();
    virtual FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data);
    virtual bool IsA(int32_t type);
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();
    virtual void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse);
    virtual void OnFrameRender(CRenderBatch* batch, uint32_t layer);

    CSimpleMovieFrame(CSimpleFrame* parent);
    void CloseAudio();
    void CloseCaptions();
    void CloseVideo();
    bool DecodeFrame(bool render);
    int32_t OpenAudio(const char* fileName, int32_t volume, uint32_t position);
    int32_t OpenCaptions(const char* fileName);
    int32_t OpenVideo(const char* fileName);
    int32_t ParseAVIFile(const char* fileName);
    void Render();
    void RunOnMovieShowSubtitleScript(const char* text);
    int32_t StartMovie(const char* fileName, int32_t volume);
    void StopMovie();
    bool UpdateTiming();
};

#endif
