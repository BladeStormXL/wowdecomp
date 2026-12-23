#ifndef ENGINE_SOURCE_OS_WIN64_OSTCPCONN_H
#define ENGINE_SOURCE_OS_WIN64_OSTCPCONN_H

#include <cstddef>
#include <cstdint>
#include <winsock2.h>
#include <mswsock.h>
#include <windows.h>
#include "engine/platform/OsTcp.h"
#include "engine/storm/SCritSect.h"
#include "engine/storm/stpl.h"
#include "engine/storm/Types.h"

class SEvent;

namespace OsNet {
extern const char* OSNETERR_INTERNAL;
extern const char* OSNETERR_WSASTARTUPFAILED;
extern const char* OSNETERR_WSASTARTUPVERSION;
extern const char* OSNETERR_SENDFAILED;
extern const char* OSNETERR_CREATETHREADFAILED;
extern const char* OSNETERR_CREATEEVENTFAILED;
extern const char* OSNETERR_BINDFAILED;
extern const char* OSNETERR_LISTENFAILED;
extern const char* OSNETERR_SOCKETFAILED;
extern const char* OSNETERR_SELECTFAILED;
extern const char* OSNETERR_ACCEPTFAILED;
extern const char* OSNETERR_PORTFAILED;
extern const char* OSNETERR_OVERLAPTYPE;
extern const char* OSNETERR_LISTENCLOSED;
extern const char* OSNETERR_ACCEPTEXFAILED;

enum SELECTSET {
    SELECTSET_FIRST = 0,
    SELECTSET_R = 0,
    SELECTSET_W = 1,
    SELECTSET_E = 2,
    SELECT_MAX = 3,
};

enum OVERLAPTYPE {
    OVERLAPTYPE_READ = 0,
    OVERLAPTYPE_WRITE = 1,
    OVERLAPTYPE_ACCEPT = 2,
};

enum OUTPUTSTATE {
    OUTPUTSTATE_WAITING = 0,
    OUTPUTSTATE_WRITING = 1,
    OUTPUTSTATE_COMPLETED = 2,
};

enum CONNLIST {
    CONNLIST_LOOP_CONNECTED = 0,
    CONNLIST_TCP_CONNECTED = 1,
    CONNLIST_UDP_CONNECTED = 2,
    CONNLIST_FILE_CONNECTED = 3,
    CONNLISTS = 4,
    CONNLIST_NONE = 4,
};

struct NETSELECTSETS;
struct TCPACCEPT;
struct TCPNET;

typedef int (WSAAPI* WSARECVPROC)(SOCKET s, LPWSABUF buffers, DWORD bufferCount, LPDWORD bytesReceived, LPDWORD flags, LPWSAOVERLAPPED overlapped, LPWSAOVERLAPPED_COMPLETION_ROUTINE completionRoutine);
typedef int (WSAAPI* WSASENDPROC)(SOCKET s, LPWSABUF buffers, DWORD bufferCount, LPDWORD bytesSent, DWORD flags, LPWSAOVERLAPPED overlapped, LPWSAOVERLAPPED_COMPLETION_ROUTINE completionRoutine);

struct LOCKEDLONG {
    volatile LONG m_value;
};

struct NETOVERLAP {
    OVERLAPPED m_overlapped;
    OVERLAPTYPE m_type;
};

struct OUTPUT : public TSLinkedNode<OUTPUT> {
    NETOVERLAP m_overlap;
    OUTPUTSTATE m_state;
    uint32_t m_time;
    uint32_t m_bytes;
    uint32_t m_dataBytes;
    uint8_t* m_data;
    SEvent* m_completionEvent;

    OUTPUT();
    ~OUTPUT();
};

struct NETSELSOCK {
    SOCKET m_sock;

    virtual void Selected(TCPNET* pnet, SELECTSET selectSet) = 0;
    virtual BOOL IsClosed();
    virtual void AddToSelectSets(NETSELECTSETS* selectSets) = 0;
};

struct NETSELSOCKPTR : public TSHashObject<NETSELSOCKPTR, HASHKEY_NONE> {
    NETSELSOCK* ptr;
};

struct NETSELECTSETS {
    TCPNET* m_net;
    fd_set m_sets[SELECT_MAX];
    TSHashTableReuse<NETSELSOCKPTR, HASHKEY_NONE> m_selsockTable;

    void AddToSet(NETSELSOCK* selsock, SELECTSET selectSet);
};

struct alignas(8) NETCONN : public NETSELSOCK {
    TSLink<NETCONN> m_link;
    uint8_t m_list;
    uint8_t m_listSlot;
    uint16_t m_reserved;
    LOCKEDLONG m_refCount;
    NETCONNADDR m_connAddr;
    int32_t m_eventProcUserLock;
    NETEVENTPROC m_eventProc;
    void* m_user;
    CCritSect m_lock;
    uint32_t m_time;
    TCPNET* m_net;

    NETCONN(TCPNET* net, SOCKET sock, NETEVENTPROC eventProc, void* user, const NETCONNADDR* connAddr);
    virtual void CloseAndUnlock() = 0;
    virtual ~NETCONN();
    virtual void IncIo();
    virtual void DecIo();
    virtual void CompleteWrite(NETOVERLAP* poverlap, uint32_t bytes);
    virtual void CompleteRead(NETOVERLAP* poverlap, uint32_t bytes);
    virtual void Close();
    void DecRef();
    void Disconnect(BOOL notify);
    void GetEventProcAndUser(NETEVENTPROC& eventProc, void*& user);
    int32_t NoteConnect();
    int32_t NoteData(void* data, uint32_t bytes, uint32_t* bytesProcessed, const NETCONNADDR* connAddr);
    int32_t NoteDisconnect();
};

struct NETCONNFULL : public NETCONN {
    NETCONNFULL(TCPNET* net, SOCKET sock, NETEVENTPROC eventProc, void* user, const NETCONNADDR* connAddr);
    virtual void Send(const void* data, uint32_t bytes) = 0;
    virtual OS_SEND SendSync(const void* data, uint32_t bytes, uint32_t* bytesSent, uint32_t timeout) = 0;
    virtual void SetNagle(BOOL enable) = 0;
    virtual int32_t SetWindow(uint32_t size) = 0;
    virtual void SetRecvTimeout(uint32_t timeout) = 0;
};

struct TCPCONN : public NETCONNFULL {
    TSList<OUTPUT, TSGetLink<OUTPUT> > m_outputList;
    uint32_t m_bytes;
    uint8_t m_data[1460];

    TCPCONN(TCPNET* net, SOCKET sock, NETEVENTPROC eventProc, void* user, const NETCONNADDR* connAddr);
    protected:
    virtual void CloseAndUnlock();
    public:
    virtual ~TCPCONN();
    protected:
    virtual void CompleteWrite(NETOVERLAP* poverlap, uint32_t bytes);
    virtual void CompleteRead(NETOVERLAP* poverlap, uint32_t bytes);
    public:
    virtual void Send(const void* data, uint32_t bytes);
    virtual OS_SEND SendSync(const void* data, uint32_t bytes, uint32_t* bytesSent, uint32_t timeout);
    virtual void SetNagle(BOOL enable);
    virtual int32_t SetWindow(uint32_t size);
    virtual void SetRecvTimeout(uint32_t timeout);
    virtual void StartWriteAndLeaveLock(OUTPUT* poutput) = 0;
    virtual void StartRead() = 0;

    private:
    OUTPUT* LockedEnqueue(const void* data, uint32_t bytes);
};

struct IOTCPCONN : public TCPCONN {
    LOCKEDLONG m_ioCount;
    NETOVERLAP m_readOverlap;

    IOTCPCONN(TCPNET* net, HANDLE port, SOCKET sock, NETEVENTPROC eventProc, void* user, const NETCONNADDR* connAddr, const void* data, uint32_t bytes);
    private:
    virtual void Selected(TCPNET* pnet, SELECTSET selectSet);
    virtual void AddToSelectSets(NETSELECTSETS* selectSets);
    virtual void IncIo();
    virtual void DecIo();
    virtual void StartWriteAndLeaveLock(OUTPUT* poutput);
    virtual void StartRead();
};

struct SLTCPCONN : public TCPCONN {
    SLTCPCONN(TCPNET* net, SOCKET sock, NETEVENTPROC eventProc, void* user, const NETCONNADDR* connAddr, const void* data, uint32_t bytes);
    private:
    virtual void Selected(TCPNET* pnet, SELECTSET selectSet);
    virtual void AddToSelectSets(NETSELECTSETS* selectSets);
    virtual void StartWriteAndLeaveLock(OUTPUT* poutput);
    virtual void StartRead();
    void ContinueRead();
    void ContinueWrite();
};

struct TCPLISTEN : public NETSELSOCK {
    TSLink<TCPLISTEN> m_link;
    uint32_t m_portAddr;
    NETEVENTPROC m_eventProc;
    void* m_user;
    BOOL m_enabled;
    TSList<TCPACCEPT, TSGetLink<TCPACCEPT> > m_acceptList;
};

struct TCPACCEPT : public TSLinkedNode<TCPACCEPT> {
    NETOVERLAP m_overlap;
    CCritSect m_lock;
    uint8_t m_addr[64];
    TCPLISTEN* m_listen;
    SOCKET m_sock;

    SOCKET Complete(NETCONNADDR* connAddr, int32_t makeSock);
    void Init();
};

struct NETCONNECT : public NETSELSOCK {
    TSLink<NETCONNECT> m_link;
    void* m_user;
    void* m_data;
    uint32_t m_bytes;
};

template <class T, int LINKOFFSET, int SLOTS>
struct TSSlottedListEx {
    TSExplicitList<T, LINKOFFSET> m_lists[SLOTS];
    CCritSect m_locks[SLOTS];
    LOCKEDLONG m_linkSlot;
    LOCKEDLONG m_count;

    virtual ~TSSlottedListEx();
    uint8_t LinkNode(T* ptr);
    void UnlinkNode(T* ptr, uint8_t slot);
};

struct TCPNET {
    static TCPNET* s_pnet;
    static HSLOG s_log;
    static int32_t s_qpcexists;
    static float s_qpctoms;
    static WSARECVPROC s_WSARecv;
    static WSASENDPROC s_WSASend;
    static LPFN_GETACCEPTEXSOCKADDRS s_GetAcceptExSockaddrs;
    static LPFN_ACCEPTEX s_AcceptEx;

    static void LogWrite(const char* format, ...);

    LOCKEDLONG m_refCount;
    uint32_t m_pumpThreadCount;
    TSGrowableArray<void*> m_pumpThreads;
    void* m_udpPumpThread;
    void* m_udpPumpEvent;
    CCritSect m_loopLock;
    uint8_t m_loopLists[0x24];
    TSSlottedListEx<NETCONN, 8, 8> m_connList[CONNLISTS];
    void* m_listenThread;
    TSSlottedListEx<TCPLISTEN, 8, 1> m_listenList;
    void* m_baseThread;
    void* m_baseEvent;
    int32_t m_baseTcpShutdown;
    void* m_baseTcpShutdownEvent;
    TSSlottedListEx<NETCONNECT, 8, 1> m_connectList[CONNLISTS];
    HANDLE m_port;
    LOCKEDLONG m_hostAddrInfoCount;
    void* m_hostAddrInfoLock;
    uint32_t m_hostAddrInfoId;
    uint8_t m_hostAddrInfoList[0xC];

    void CompleteAcceptEx(TCPACCEPT* accept, int32_t makeConn);
    void LinkConn(NETCONN* conn, CONNLIST tolist);
    void Pump(uint32_t timeout);

    private:
    void IoPump(uint32_t timeout);
    void TcpMakeConn(SOCKET sock, NETEVENTPROC eventProc, void* user, const NETCONNADDR* connAddr, const void* data, uint32_t bytes);
    static int32_t s_pumpShutdown;
};
}

#endif
