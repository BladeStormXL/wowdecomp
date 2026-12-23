#ifndef ENGINE_SOURCE_STORM_SOURCE_IOUNIT_IOFILEUNIT_H
#define ENGINE_SOURCE_STORM_SOURCE_IOUNIT_IOFILEUNIT_H

#include <cstddef>
#include <cstdint>

namespace Storm {

class IORefcount {
    public:
    IORefcount* m_refcount;
    int32_t m_count;

    virtual ~IORefcount();
    void Release();
};

struct IOFileParam {
    const char* m_name;
    uint32_t m_access;
    uint32_t m_share;
    uint32_t m_creation;
    uint32_t m_flags;
};

class IOUnit {
    public:
    IORefcount* m_refcount;
    int32_t m_count;

    IOUnit();
    virtual ~IOUnit();
    virtual bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) = 0;
    virtual bool Write(const void* buffer, int64_t offset, uint32_t count) = 0;
    virtual bool Flush() = 0;
    virtual bool GetFileSize(int64_t* size) = 0;
    virtual bool SetFileSize(int64_t size) = 0;
    virtual void* Win32Handle() = 0;

    void Release();
};

class IOWin32FileUnit : public IOUnit {
    public:
    static IOWin32FileUnit* Open(const IOFileParam* param);

    void* m_handle;
    int64_t m_position;

    IOWin32FileUnit(void* handle);
    virtual ~IOWin32FileUnit();
    virtual bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead);
    virtual bool Write(const void* buffer, int64_t offset, uint32_t count);
    virtual bool Flush();
    virtual bool GetFileSize(int64_t* size);
    virtual bool SetFileSize(int64_t size);
    virtual void* Win32Handle();

    bool Seek(int64_t offset);
};

class IOUnbufferedFileUnit : public IOUnit {
    public:
    static IOUnbufferedFileUnit* Open(const IOFileParam* param);

    IOUnit* m_unit;
    int64_t m_size;
    void* m_buffer;
    uint32_t m_alignMask;
    char m_path[260];

    IOUnbufferedFileUnit(void* handle, const IOFileParam* param);
    virtual ~IOUnbufferedFileUnit();
    virtual bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead);
    virtual bool Write(const void* buffer, int64_t offset, uint32_t count);
    virtual bool Flush();
    virtual bool GetFileSize(int64_t* size);
    virtual bool SetFileSize(int64_t size);
    virtual void* Win32Handle();
};

class IOFileUnit {
    public:
    static IOUnit* Create(const IOFileParam& param, IOUnit* next);
};

}

#endif
