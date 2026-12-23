#ifndef WOW_SOURCE_WOWSERVICES_WOWCONNECTIONNET_H
#define WOW_SOURCE_WOWSERVICES_WOWCONNECTIONNET_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/storm/SLock.h"
#include "engine/storm/SThread.h"
#include "game/network/login/Types.h"
#include "game/network/connection/WowConnection.h"

class WowConnectionNet {
    public:
    // Work requested for a connection by the network thread; names follow the WowConnection handlers.
    enum SERVICE_FLAGS : uint32_t {
        SERVICE_WRITES = 0x1,
        SERVICE_READS = 0x2,
        SERVICE_EXCEPTIONS = 0x4,
        SERVICE_DISCONNECT = 0x8,
    };

#pragma pack(push, 1)
    private:
    struct WORKER {
        WowConnectionNet* owner;
        SThread thread;
        int32_t index;
        WowConnection* serviceConn;
        SEvent event;
        bool quit;
        SCritSect lock;
        uint8_t unused_003D[3];
        uint32_t lastTime;

        WORKER();
    };
#pragma pack(pop)

    SThread m_thread;
    SEvent m_stopEvent;
    bool m_stop;
    uint8_t unused_0009[3];
    int32_t m_numWorkers;
    WowConnectionNet::WORKER m_workers[32];
    SCritSect m_connectionsLock;
    TSExplicitList<WowConnection, offsetof(WowConnection, m_netLink)> m_connections;
    SSemaphore m_workerSemaphore;
    TSList<WowConnection::SENDNODE> unused_08C8;
    TSList<WowConnection::SENDNODE> unused_08D4;
    SSemaphore m_serviceSemaphore;
    void (*m_threadInit)();
    void* m_event;
    uint8_t unused_08EC;
    bool m_networkStarted;
    uint8_t unused_08EE[2];

    public:
    WowConnectionNet(int32_t numThreads, void (*threadInit)());
    ~WowConnectionNet();
    void Add(WowConnection* conn);
    void Delete(WowConnection* conn);
    void PlatformChangeState(WowConnection* conn, WOW_CONN_STATE oldState);
    void PlatformDestroy();
    void PlatformDestruct(WowConnection* conn);
    void PlatformInit(bool useEngine);
    void Remove(WowConnection* conn);
    void Stop();
    void Start();

    private:
    static uint32_t STORMAPI NetworkThreadProc(void* param);
    static uint32_t STORMAPI WorkerThreadProc(void* param);
    void PlatformStop();

    public:
    void PlatformAdd(WowConnection* conn);
    void PlatformRun();
    void PlatformRemove(WowConnection* conn);
    void PlatformWorkerReady();
    void RunWorker(int32_t id);
    void Service(WowConnection* connection, uint32_t flags);
    void SignalWorker(WowConnection* conn, uint32_t flags);
};

#endif
