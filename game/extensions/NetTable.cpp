#include "game/extensions/Common.h"
#include "engine/base/CDataStore.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/network/connection/NetClient.h"

// The table "net": the messages whose number the client does not know, in and out.

namespace ExtensionTables {
    void (*g_characterCreate)();

    static int (*s_receive)(uint32_t opcode, uint32_t time, const uint8_t* body, uint32_t size);

    static uint32_t ApiFirstOpcode() {
        return NUM_MSG_TYPES;
    }

    // The message is whole and its number is read: what is left is its body.
    static int32_t Receive(uint32_t msgId, uint32_t timeReceived, CDataStore* msg) {
        if (!s_receive || !OnMainThread()) {
            return 0;
        }

        uint32_t size = msg->m_size - msg->m_read;
        void* body = nullptr;
        msg->GetDataInSitu(body, size);

        // A message may be handled while a script runs: its taint is not the one of the function of the DLL.
        Taint found = TaintSetAside();
        bool taken = s_receive(msgId, timeReceived, static_cast<const uint8_t*>(body), size) != 0;
        TaintSet(found);
        return taken;
    }

    static void ApiSetReceive(int (*fn)(uint32_t opcode, uint32_t time, const uint8_t* body, uint32_t size)) {
        if (OnMainThread()) {
            s_receive = fn;
            NetClient::s_unknownMessageHandler = fn ? Receive : nullptr;
        }
    }

    static int ApiConnected() {
        return OnMainThread() && g_clientConnection && g_clientConnection->GetNetState() == NS_CONNECTED;
    }

    // A message of the client is its number on four bytes and its body, and its size is written on two bytes: the
    // longer form, on three, is only known to be read by the client.
    static const uint32_t MAX_SEND_BODY = EXT_NET_SEND_MAX;
    static_assert(EXT_NET_SEND_MAX + sizeof(uint32_t) == 0x7FFF, "a size on two bytes");

    static int ApiSend(uint32_t opcode, const void* body, uint32_t size) {
        if (!ApiConnected() || (!body && size) || size > MAX_SEND_BODY) {
            return 0;
        }

        CDataStore msg;
        msg.Put(opcode);

        if (size) {
            msg.PutData(body, size);
        }

        msg.Finalize();
        g_clientConnection->Send(&msg);
        return 1;
    }

    static void ApiSetCharacterCreate(void (*fn)()) {
        if (OnMainThread()) {
            g_characterCreate = fn;
        }
    }

    void NetForget() {
        StopServing();
        s_receive = nullptr;
        NetClient::s_unknownMessageHandler = nullptr;
        g_characterCreate = nullptr;
    }

    const ext_net_api g_net = {
        sizeof(ext_net_api),
        EXT_NET_VERSION,
        ApiFirstOpcode,
        ApiSetReceive,
        ApiConnected,
        ApiSend,
        ApiSetCharacterCreate,
    };
}
