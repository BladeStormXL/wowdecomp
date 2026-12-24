#include "tools/scripted-world/ScriptedWorld.h"

#include <chrono>

#include "engine/base/CDataStore.h"
#include "game/network/client-services/ClientServices.h"
#include "game/network/connection/NetClient.h"

// Does a handler of the client read the whole message the server wrote?
//
// A message the scripted server writes too long or too short is a mistake of the tool that nothing else would show:
// the handler stops where it wants. Before each delivery the handlers of the client are looked at, and each one is
// replaced by a function that calls it, then compares what it read with the size of the message. What was left unread
// is written in the trace, and fails the scene unless the scene allows it.

// The table of handlers is private to NetClient. A pointer to a private member may be named in an explicit
// instantiation: this is the standard way to read it without changing the class.
template <typename Tag, typename Tag::type Member>
struct MemberOf {
    friend typename Tag::type Get(Tag) {
        return Member;
    }
};

struct HandlersTag {
    typedef MESSAGE_HANDLER (NetClient::*type)[NUM_MSG_TYPES];
    friend type Get(HandlersTag);
};

template struct MemberOf<HandlersTag, &NetClient::m_handlers>;

static MESSAGE_HANDLER s_original[NUM_MSG_TYPES];
static uint32_t s_unread;
// The time the client spent in the handlers of each message, and how many times it was given one.
static uint64_t s_nanoseconds[NUM_MSG_TYPES];
static uint32_t s_calls[NUM_MSG_TYPES];

static int32_t Watch(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    MESSAGE_HANDLER original = msgId < NUM_MSG_TYPES ? s_original[msgId] : nullptr;

    if (!original) {
        return 0;
    }

    uint32_t size = msg->m_size;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    int32_t result = original(param, msgId, time, msg);
    s_nanoseconds[msgId] += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
    s_calls[msgId]++;

    // Some handlers rewind the message (CDataStore::Reset) for a second reader: nothing can be said then. A handler that
    // reads nothing leaves the place after the opcode, and is told.
    if (msg->m_size == size && msg->m_read != size && msg->m_read >= 2) {
        s_unread++;
        NoteUnread(msgId, msg->m_read - 2, size - 2);
    }

    return result;
}

void HandlerTime(uint32_t opcode, uint64_t* nanoseconds, uint32_t* calls) {
    *nanoseconds = opcode < NUM_MSG_TYPES ? s_nanoseconds[opcode] : 0;
    *calls = opcode < NUM_MSG_TYPES ? s_calls[opcode] : 0;
}

void WatchHandlers() {
    // Not ClientServices::Connection(): that one still names a connection the client has deleted.
    NetClient* client = g_clientConnection;

    if (!client) {
        return;
    }

    MESSAGE_HANDLER* handlers = client->*Get(HandlersTag());

    for (uint32_t i = 0; i < NUM_MSG_TYPES; i++) {
        if (handlers[i] && handlers[i] != Watch) {
            s_original[i] = handlers[i];
            handlers[i] = Watch;
        }
    }
}

// A handler entered between the look of a frame and the delivery, by a handler of the same frame for instance, is
// replaced at once.
extern "C" {
void __real__ZN9NetClient17SetMessageHandlerE10NETMESSAGEPFiPvS0_jP10CDataStoreES1_(NetClient* self, NETMESSAGE msgId, MESSAGE_HANDLER handler, void* param);

void __wrap__ZN9NetClient17SetMessageHandlerE10NETMESSAGEPFiPvS0_jP10CDataStoreES1_(NetClient* self, NETMESSAGE msgId, MESSAGE_HANDLER handler, void* param) {
    __real__ZN9NetClient17SetMessageHandlerE10NETMESSAGEPFiPvS0_jP10CDataStoreES1_(self, msgId, handler, param);

    if (self == g_clientConnection) {
        WatchHandlers();
    }
}
}
