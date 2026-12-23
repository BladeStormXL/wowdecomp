#pragma once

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
    ~IOWin32FileUnit() override;
    bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) override;
    bool Write(const void* buffer, int64_t offset, uint32_t count) override;
    bool Flush() override;
    bool GetFileSize(int64_t* size) override;
    bool SetFileSize(int64_t size) override;
    void* Win32Handle() override;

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
    ~IOUnbufferedFileUnit() override;
    bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) override;
    bool Write(const void* buffer, int64_t offset, uint32_t count) override;
    bool Flush() override;
    bool GetFileSize(int64_t* size) override;
    bool SetFileSize(int64_t size) override;
    void* Win32Handle() override;
};

class IOFileUnit {
    public:
    static IOUnit* Create(const IOFileParam& param, IOUnit* next);
};

}
