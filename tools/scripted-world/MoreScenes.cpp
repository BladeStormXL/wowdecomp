#include "tools/scripted-world/ScriptedWorld.h"

#include <winsock2.h>
#include <windows.h>
#include "game/network/Types.h"
#include "game/ui/chat/ChatFrame.h"

// Scenes that are not about the entities: the exchange of messages and of Lua between a server and what runs in the
// client, and the two refusals of the tool itself. They are entered in the list by a SceneEntry, as a scene file from
// another folder is (SCRIPTED_WORLD_EXTRA_SCENES).

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };

// ---- Scene "messages": a body on an opcode the client does not know, what the client sends compared byte for byte,
// Lua run in the interface and a global read back, an addon of the run folder, the interface loaded again.

static const uint16_t OPCODE_UNKNOWN = 0x600;
static Thing s_witness;

static Out Body(uint32_t size) {
    Out out;

    for (uint32_t i = 0; i < size; i++) {
        out.U8(static_cast<uint8_t>(i * 7 + 3));
    }

    return out;
}

static std::string Global(const char* name) {
    std::string value;
    return LuaGlobal(name, value) ? value : "(nil)";
}

static void SceneMessages(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);

    script.After(1000, "the server sends 16 bytes, then 65,600 bytes, on an opcode the client does not know", [] {
        Body(16).Send(OPCODE_UNKNOWN);
        Body(65600).Send(OPCODE_UNKNOWN);
        s_witness = MakeUnit(900003, 4000, "Town Crier", PLACE[0] + 4.0f, PLACE[1], PLACE[2], 0.0f);
        Update().Create(s_witness).Send();
    });
    script.When("the client read past them: the unit sent after them is there", [] { return HasObject(s_witness.guid); }, 5000, [] {
        Check(InWorld(), "still in the world");
    });

    script.After(200, "Lua is run in the interface and a global is read back", [] {
        RunLua("ScriptedWorld_Mark = 'set by the scene' ScriptedWorld_Secure = issecure() and 'secure' or 'tainted'");
        Check(Global("ScriptedWorld_Mark") == "set by the scene", "the global the scene set reads: %s", Global("ScriptedWorld_Mark").c_str());
        Check(Global("ScriptedWorld_Secure") == "secure", "Lua run by the scene is %s", Global("ScriptedWorld_Secure").c_str());
        Check(Global("ScriptedWorld_Nothing") == "(nil)", "a global nobody set reads: %s", Global("ScriptedWorld_Nothing").c_str());
    });

    script.After(200, "the addon of the run folder is asked for a message", [] {
        Check(Global("ScriptedWorldEcho_Loaded") == "loaded", "the addon ScriptedWorldEcho is %s (run.sh --addon <tools/scripted-world/addon/ScriptedWorldEcho>)", Global("ScriptedWorldEcho_Loaded").c_str());
        Check(Global("ScriptedWorldEcho_Secure") == "tainted", "the code of the addon is %s", Global("ScriptedWorldEcho_Secure").c_str());
        RunLua("ScriptedWorldEcho_Ask = 'hello from the addon'");
    });
    script.When("the client sent it", [] { return !LinkSent(CMSG_MESSAGECHAT).empty(); }, 5000, [] {
        // Script_SendAddonMessage: the kind of chat, the language of addons, the target of a whisper, the prefix and
        // the text with a tab between them.
        Out expected;
        expected.U32(CHAT_MSG_WHISPER).U32(LANG_ADDON).Str("Echo").Str("SWE\thello from the addon");
        const std::vector<uint8_t>& sent = LinkSent(CMSG_MESSAGECHAT).back();
        Check(sent == expected.bytes, "the message of the addon has the %u bytes expected (%u sent)", static_cast<uint32_t>(expected.bytes.size()), static_cast<uint32_t>(sent.size()));
        Check(LinkSent(OPCODE_UNKNOWN + 1).empty(), "nothing was sent on 0x%03X: nobody in this scene writes there", OPCODE_UNKNOWN + 1);
    });

    script.After(500, "the interface is loaded again", [] {
        RunLua("ReloadUI()");
    });
    script.When("the interface is new: the global of the scene is gone, the addon is loaded", [] { return Global("ScriptedWorld_Mark") == "(nil)" && Global("ScriptedWorldEcho_Loaded") == "loaded"; }, 60000, [] {
        Check(InWorld() && HasObject(s_witness.guid), "still in the world, with the unit");
        Check(Global("ScriptedWorldEcho_Sent") == "(nil)", "the addon starts again: it sent %s messages", Global("ScriptedWorldEcho_Sent").c_str());
        RunLua("ScriptedWorldEcho_Ask = 'hello again'");
    });
    script.When("the addon sent a second message", [] { return LinkSent(CMSG_MESSAGECHAT).size() >= 2; }, 5000, [] {
        Out expected;
        expected.U32(CHAT_MSG_WHISPER).U32(LANG_ADDON).Str("Echo").Str("SWE\thello again");
        Check(LinkSent(CMSG_MESSAGECHAT).back() == expected.bytes, "the second message of the addon has the bytes expected");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_messages("messages", "an unknown opcode with a long body, what the client sends byte for byte, Lua and a global, an addon, the interface loaded again", SceneMessages);

// ---- Scene "way-out": the tool's own proof that a call that would leave the computer fails the run (code 6).

static void SceneWayOut(Script& script) {
    script.When("the login screen is there", AtLogin, 120000, [] {
        hostent* found = gethostbyname("scripted-world.invalid");
        Check(!found, "the lookup of a name was answered no");
    });
    StepsQuit(script);
}

static SceneEntry s_wayOut("way-out", "the scene itself looks a name up on the network: the run must end with the code 6", SceneWayOut);

// ---- Scene "memory": the tool's own proof that the limit of memory holds (code 123).

static void SceneMemory(Script& script) {
    script.When("the login screen is there", AtLogin, 120000, [] {
        const size_t gigabyte = 1024u * 1024u * 1024u;
        size_t limit = static_cast<size_t>(strtoull(Option("memory", "4"), nullptr, 10)) * gigabyte;
        void* whole = VirtualAlloc(nullptr, limit, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        Check(!whole, "the system refuses one block as large as the limit");

        if (whole) {
            VirtualFree(whole, 0, MEM_RELEASE);
        }

        // Then block after block, as a fault that grows from frame to frame: the tool ends the run before the limit.
        for (uint32_t i = 0; i < 1024; i++) {
            if (!VirtualAlloc(nullptr, 64 * 1024 * 1024, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
                MemoryStop();
            }

            MemoryFrame();
        }
    });
    StepsQuit(script);
}

static SceneEntry s_memory("memory", "the scene itself takes memory without end: the run must end with the code 123", SceneMemory);

// ---- Scene "unread": the tool's own proof that a message its server wrote too long is seen (code 1).

static void SceneUnread(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(500, "the server writes four bytes too many after the destruction of an object nobody made", [] {
        // Packet_SMSG_DESTROY_OBJECT: the GUID and a byte.
        Out out;
        out.U64(GuidUnit(900003, 4999)).U8(0).U32(0xDEADBEEF);
        out.Send(SMSG_DESTROY_OBJECT);
    });
    script.After(500, "the handler was seen to stop before the end", [] {});
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_unread("unread", "the server writes a message too long: the run must end with the code 1", SceneUnread);
