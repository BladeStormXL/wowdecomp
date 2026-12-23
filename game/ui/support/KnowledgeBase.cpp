#include "game/ui/support/KnowledgeBase.h"
#include <cstdlib>
#include "engine/base/DynamicString.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/app/Client.h"
#include "game/data/db/DBClient.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "engine/ui/script/FrameScript.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "game/ui/support/CKBSystem.h"
#include "third-party/lua-5.1/src/lua.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "game/data/names/ValidateName.h"
#include "game/ui/support/CKBSystem.h"
#include "engine/base/CDataStore.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/support/CKBIterator.h"

CKBPage* CKBPage::s_pLoadingQueue_Head;

CKBPage::CKBPage() {
    this->m_eState = CKBPage::PAGE_STATE::IDLE;
    this->m_data = nullptr;
    this->m_pXMLTree = nullptr;
    this->m_pLoadingQueue_Next = nullptr;
    this->m_inQueue = 0;
}

bool CKBPage::_LoadingCallback(void* param, const char* data, uint32_t size, bool done, HTTPError::ErrorCode error) {
    CKBPage* pPage = static_cast<CKBPage*>(param);

    STORM_ASSERT(pPage);

    if (!pPage) {
        return false;
    }

    pPage->m_lock.Enter();
    bool loading = pPage->m_eState == CKBPage::KBState_LoadInProgress;

    if (!done) {
        if (!data) {
            loading = false;
        }

        if (!size) {
            pPage->m_lock.Leave();
            return true;
        }
    }

    if (error || !loading) {
        if (error == 2) {
            pPage->m_eState = CKBPage::PAGE_STATE::TIMEOUT;
        } else if (error == 3) {
            pPage->m_eState = CKBPage::PAGE_STATE::NOT_FOUND;
        } else {
            pPage->m_eState = CKBPage::PAGE_STATE::CALLBACK_FAILED;
        }

        pPage->m_lock.Leave();
        return false;
    }

    if (!pPage->m_data) {
        pPage->m_data = new (SMemAlloc(sizeof(CDynamicString), __FILE__, __LINE__, 0)) CDynamicString();
        pPage->m_data->SetCapacity(0x8000);
    }

    if (!pPage->m_data) {
        pPage->m_eState = CKBPage::PAGE_STATE::BUFFER_ALLOCATION_FAILED;
        pPage->m_lock.Leave();
        return false;
    }

    pPage->m_data->Append(data, size);

    if (!done) {
        pPage->m_lock.Leave();
        return true;
    }

    if (pPage->m_pXMLTree) {
        XMLTree_Free(pPage->m_pXMLTree);
    }

    pPage->m_pXMLTree = XMLTree_Load(pPage->m_data->m_buffer, pPage->m_data->m_length);
    CDynamicString* buffer = pPage->m_data;

    if (buffer) {
        buffer->~CDynamicString();
        SMemFree(buffer, "delete", SLOG_FUNCTION, 0);
    }

    pPage->m_data = nullptr;

    if (!pPage->m_pXMLTree) {
        pPage->m_eState = CKBPage::PAGE_STATE::XML_LOAD_FAILED;
        pPage->m_lock.Leave();
        return false;
    }

    pPage->_ComputeCachedData();
    pPage->m_eState = CKBPage::KBState_LoadSuccessful;
    pPage->m_lock.Leave();
    return true;
}

CKBPage::~CKBPage() {
    if (this->m_pXMLTree) {
        XMLTree_Free(this->m_pXMLTree);
        XMLTree_Cleanup();
    }

    if (this->m_data) {
        CDynamicString* data = this->m_data;
        data->~CDynamicString();
        SMemFree(data, "delete", SLOG_FUNCTION, 0);
    }
}

void CKBPage::_ComputeCachedData() {
}

int32_t CKBPage::_BeginLoading() {
    STORM_ASSERT(m_eState != KBState_LoadInProgress);
    this->m_eState = KBState_LoadInProgress;
    STORM_ASSERT(s_pLoadingQueue_Head != this);
    this->m_pLoadingQueue_Next = CKBPage::s_pLoadingQueue_Head;
    CKBPage::s_pLoadingQueue_Head = this;
    this->m_inQueue = 1;
    return 1;
}

XMLNode* CKBPage::_GetRoot(CKBIterator& iterator) {
    XMLNode* root = XMLTree_GetRoot(this->m_pXMLTree);

    if (root) {
        iterator.m_node = root;
        iterator.m_index = 0;
    }

    return root;
}

int32_t CKBPage::_GetInt(XMLNode* node, const char* attribute) const {
    if (!this->CanReadXMLTree() || !node) {
        return 0;
    }

    const char* value = node->GetAttributeByName(attribute);
    return value ? atol(value) : 0;
}

const char* CKBPage::_GetBodyString(XMLNode* node) const {
    if (!this->CanReadXMLTree()) {
        return nullptr;
    }

    return node->m_body;
}

bool CKBPage::_GetBodyBool(const char* element, const char* child) const {
    const char* body = this->_GetBodyString(element, child);
    return body && !SStrCmpI(body, "true", STORM_MAX_STR);
}

bool CKBPage::_GetBool(XMLNode* node, const char* attribute) const {
    if (!this->CanReadXMLTree() || !node) {
        return false;
    }

    const char* value = node->GetAttributeByName(attribute);
    return value && !SStrCmpI(value, "true", STORM_MAX_STR);
}

int32_t CKBPage::_GetInt(const char* element, const char* attribute) const {
    if (!this->CanReadXMLTree()) {
        return 0;
    }

    XMLNode* root = XMLTree_GetRoot(this->m_pXMLTree);

    if (!root) {
        return 0;
    }

    XMLNode* node = root->GetChildByName(element);

    if (!node) {
        return 0;
    }

    const char* value = node->GetAttributeByName(attribute);
    return value ? atol(value) : 0;
}

const char* CKBPage::_GetBodyString(const char* element, const char* child) const {
    if (!this->CanReadXMLTree()) {
        return nullptr;
    }

    XMLNode* root = XMLTree_GetRoot(this->m_pXMLTree);

    if (!root) {
        return nullptr;
    }

    XMLNode* node = root->GetChildByName(element);

    if (!node) {
        return nullptr;
    }

    node = node->GetChildByName(child);
    return node ? node->m_body : nullptr;
}

int32_t CKBPage::_GetBodyInt(const char* element, const char* child) const {
    const char* body = this->_GetBodyString(element, child);
    return body ? atol(body) : 0;
}

void CKBPage::_SendSuccessEvent() {
}

void CKBPage::_SendFailureEvent() {
}

void CKBPage::Initialize() {
}

void CKBPage::UpdateLoadingQueue() {
    CKBPage* pPrevPage = nullptr;
    CKBPage* pCurPage = CKBPage::s_pLoadingQueue_Head;

    while (pCurPage) {
        if (pCurPage->m_eState == CKBPage::KBState_LoadInProgress) {
            pPrevPage = pCurPage;
            pCurPage = pCurPage->m_pLoadingQueue_Next;
            continue;
        }

        if (pPrevPage) {
            STORM_ASSERT(pCurPage->m_pLoadingQueue_Next != pPrevPage);
            pPrevPage->m_pLoadingQueue_Next = pCurPage->m_pLoadingQueue_Next;
        } else {
            CKBPage::s_pLoadingQueue_Head = pCurPage->m_pLoadingQueue_Next;
        }

        if (pCurPage->m_eState == CKBPage::KBState_LoadSuccessful) {
            pCurPage->_SendSuccessEvent();
        } else {
            pCurPage->_SendFailureEvent();
        }

        CKBPage* next = pCurPage->m_pLoadingQueue_Next;
        pCurPage->m_inQueue = 0;
        pCurPage->m_pLoadingQueue_Next = nullptr;
        pCurPage = next;
    }
}

void CKBPage::Shutdown() {
    while (CKBPage::s_pLoadingQueue_Head) {
        OsSleep(1);
        CKBPage::UpdateLoadingQueue();
    }
}

static int32_t Script_KBSystem_GetMOTD(lua_State* L) {
    lua_pushstring(L, s_motd.m_buffer);
    return 1;
}

static int32_t Script_KBSystem_GetServerStatus(lua_State* L) {
    lua_pushstring(L, s_serverStatus.m_buffer);
    return 1;
}

static int32_t Script_KBSystem_GetServerNotice(lua_State* L) {
    lua_pushstring(L, s_serverNotice.m_buffer);
    return 1;
}

// The knowledge base was a set of web pages, and the client loads none: a load fails at once and every reader answers
// as it does while its page is not loaded.
static int32_t Script_KB_NotLoaded(lua_State* L) {
    lua_pushboolean(L, 0);
    return 1;
}

static int32_t Script_KBSetup_BeginLoading(lua_State*) {
    if (CGGameUI::m_initialized) {
        FrameScript_SignalEvent(SCRIPT_EVENT_KNOWLEDGE_BASE_SETUP_LOAD_FAILURE, nullptr);
    }

    return 0;
}

static int32_t Script_KBArticle_BeginLoading(lua_State*) {
    if (CGGameUI::m_initialized) {
        FrameScript_SignalEvent(SCRIPT_EVENT_KNOWLEDGE_BASE_ARTICLE_LOAD_FAILURE, nullptr);
    }

    return 0;
}

#define KB_NEEDS(name, page) \
    { name, [](lua_State* L) -> int { return luaL_error(L, name "() failed because " page " is not loaded"); } }

static const FrameScript_Method s_apMethodMap[] = {
    { "KBSetup_BeginLoading", &Script_KBSetup_BeginLoading },
    { "KBSetup_IsLoaded", &Script_KB_NotLoaded },
    KB_NEEDS("KBSetup_GetLanguageCount", "setup"),
    KB_NEEDS("KBSetup_GetLanguageData", "setup"),
    KB_NEEDS("KBSetup_GetCategoryCount", "setup"),
    KB_NEEDS("KBSetup_GetCategoryData", "setup"),
    KB_NEEDS("KBSetup_GetSubCategoryCount", "setup"),
    KB_NEEDS("KBSetup_GetSubCategoryData", "setup"),
    KB_NEEDS("KBSetup_GetArticleHeaderCount", "setup"),
    KB_NEEDS("KBSetup_GetArticleHeaderData", "setup"),
    KB_NEEDS("KBSetup_GetTotalArticleCount", "setup"),
    KB_NEEDS("KBQuery_BeginLoading", "setup"),
    { "KBQuery_IsLoaded", &Script_KB_NotLoaded },
    KB_NEEDS("KBQuery_GetArticleHeaderCount", "query"),
    KB_NEEDS("KBQuery_GetArticleHeaderData", "query"),
    KB_NEEDS("KBQuery_GetTotalArticleCount", "query"),
    { "KBArticle_BeginLoading", &Script_KBArticle_BeginLoading },
    { "KBArticle_IsLoaded", &Script_KB_NotLoaded },
    KB_NEEDS("KBArticle_GetData", "article"),
    { "KBSystem_GetMOTD", &Script_KBSystem_GetMOTD },
    { "KBSystem_GetServerStatus", &Script_KBSystem_GetServerStatus },
    { "KBSystem_GetServerNotice", &Script_KBSystem_GetServerNotice },
};

#undef KB_NEEDS

void KnowledgeBase_RegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_apMethodMap) / sizeof(s_apMethodMap[0]); i++) {
        FrameScript_RegisterFunction(s_apMethodMap[i].name, s_apMethodMap[i].method);
    }
}

void KnowledgeBase_UnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_apMethodMap) / sizeof(s_apMethodMap[0]); i++) {
        FrameScript_UnregisterFunction(s_apMethodMap[i].name);
    }
}

static const char s_hexDigits[] = "0123456789ABCDEF";

CDynamicString s_motd;

CDynamicString s_serverStatus;

CDynamicString s_serverNotice;

int32_t CKBSystem::_OnEvent(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* pMsg) {
    if (msgId != SMSG_MOTD) {
        return 0;
    }

    STORM_ASSERT(pMsg);

    if (!pMsg) {
        return 0;
    }

    uint32_t lineCount;
    pMsg->Get(lineCount);
    lineCount = pMsg->clampCount(lineCount, 1);

    s_motd.Free();

    for (int32_t i = 0; i < static_cast<int32_t>(lineCount); i++) {
        if (i > 0) {
            s_motd += '\n';
        }

        char line[100];
        pMsg->GetString(line, sizeof(line));
        CGChat::AddChatMessage(line, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, "MOTD", WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        s_motd += line;
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_KNOWLEDGE_BASE_SYSTEM_MOTD_UPDATED, nullptr);

    return 1;
}

void CKBSystem::Initialize() {
    ClientServices::SetMessageHandler(SMSG_MOTD, CKBSystem::_OnEvent, nullptr);
}

void CKBSystem::Shutdown() {
    s_motd.Free();
    s_serverStatus.Free();
    s_serverNotice.Free();
    ClientServices::ClearMessageHandler(SMSG_MOTD);
}

void CKBSystem::CacheServerMessage(const char* text, int32_t id) {
    if (id == 3) {
        s_serverNotice = text;
    } else {
        s_serverStatus = text;
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_KNOWLEDGE_BASE_SERVER_MESSAGE, nullptr);
}

void CKBSystem::LeaveWorld() {
}

void CKBIterator::GoToFirst() {
    if (!this->m_node) {
        return;
    }

    XMLNode* parent = this->m_node->m_parent;
    this->m_node = parent ? parent->m_child : nullptr;
    this->m_index = 0;
}

void CKBIterator::GoToNext() {
    if (!this->m_node) {
        return;
    }

    XMLNode* next = this->m_node->m_next;
    this->m_index++;
    this->m_node = next;
}

void CKBIterator::GoTo(int32_t index) {
    XMLNode* node = this->m_node;

    if (!node) {
        return;
    }

    if (this->m_index == index - 1) {
        this->m_index++;
        this->m_node = node->m_next;
        return;
    }

    if (this->m_index == index) {
        return;
    }

    if (index < 0) {
        this->m_node = nullptr;
        this->m_index = 0;
        return;
    }

    if (this->m_index > index) {
        this->GoToFirst();
        node = this->m_node;
    }

    while (this->m_index < index) {
        if (!node) {
            break;
        }

        node = node->m_next;
        this->m_index++;
    }

    this->m_node = node;
}

void CKBIterator::GoToFirstChild() {
    if (!this->m_node) {
        return;
    }

    this->m_node = this->m_node->m_child;
    this->m_index = 0;
}

void CKBIterator::GoToChild(const char* name) {
    if (!this->m_node) {
        return;
    }

    XMLNode* child = this->m_node->m_child;

    for (this->m_index = 0; child; this->m_index++) {
        if (!SStrCmpI(child->m_name.m_str, name, STORM_MAX_STR)) {
            break;
        }

        child = child->m_next;
    }

    this->m_node = child;
}
