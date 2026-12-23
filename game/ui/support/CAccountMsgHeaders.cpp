#include "game/ui/support/CAccountMsgHeaders.h"
#include "engine/base/DynamicString.h"
#include "engine/blizzard-core/util/SHA1.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/XMLTree.h"
#include "game/ui/login/CGlueMgr.h"
#include "game/ui/login/Types.h"
#include "game/network/client-services/ClientServices.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lua.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "game/ui/support/CAccountMsgBody.h"
#include "game/ui/support/CAccountMsgBody.h"

CAccountMsgHeaders g_accountMsgHeaders;

static bool AccountMsgReadCallback(void* param, const char* data, uint32_t size, bool done, HTTPError::ErrorCode error) {
    return false;
}

void CAccountMsgHeaders::_SendFailureEvent() {
    this->m_iterator.m_node = nullptr;
    this->m_count = 0;
}

const char* CAccountMsgHeaders::GetHeaderSubject(int32_t index) {
    if (this->m_eState == CKBPage::KBState_LoadInProgress || index < 0 || index >= this->m_count) {
        return nullptr;
    }

    this->m_iterator.GoTo(index);
    CKBIterator subject = this->m_iterator;
    subject.GoToChild("subject");
    return this->_GetBodyString(subject.m_node);
}

int32_t CAccountMsgHeaders::GetHeaderPriority(int32_t index) {
    if (this->m_eState == CKBPage::KBState_LoadInProgress || index < 0 || index >= this->m_count) {
        return 0;
    }

    this->m_iterator.GoTo(index);
    return this->_GetInt(this->m_iterator.m_node, "priority");
}

int32_t CAccountMsgHeaders::GetMessageId(int32_t index) {
    if (this->m_eState == CKBPage::KBState_LoadInProgress || index < 0 || index >= this->m_count) {
        return 0;
    }

    if (!this->m_iterator.m_node) {
        this->_GetRoot(this->m_iterator);
        this->m_iterator.GoToFirstChild();
    }

    this->m_iterator.GoTo(index);
    return this->_GetInt(this->m_iterator.m_node, "id");
}

int32_t CAccountMsgHeaders::GetNumUnreadUrgentMsgs() {
    int32_t count = 0;

    for (int32_t i = 0; i < this->m_count; i++) {
        if (!this->m_opened.m_data[i] && this->GetHeaderPriority(i) >= 3) {
            count++;
        }
    }

    return count;
}

int32_t CAccountMsgHeaders::GetIndexHighestPriorityUnreadMsg() {
    if (this->m_eState == CKBPage::KBState_LoadInProgress) {
        return 0;
    }

    int32_t index = 0;

    for (int32_t i = 0; i < this->m_count; i++) {
        bool read = i >= 0 && i < this->m_count && this->m_opened.m_data[i];

        if (!read && this->GetHeaderPriority(i) >= 3) {
            index = i;
        }
    }

    return index;
}

int32_t CAccountMsgHeaders::GetIndexNextUnreadMsg(int32_t index) {
    if (this->m_eState == CKBPage::KBState_LoadInProgress) {
        return -1;
    }

    for (int32_t i = 0; i < this->m_count; i++) {
        bool read = i >= 0 && i < this->m_count && this->m_opened.m_data[i];

        if (i > index && !read) {
            return i;
        }
    }

    return -1;
}

int32_t CAccountMsgHeaders::SetMsgRead(int32_t index) {
    int32_t messageId = this->GetMessageId(index);

    char accountName[1280];
    accountName[0] = '\0';
    SStrCopy(accountName, ClientServices::GetAccountName(), sizeof(accountName));

    uint8_t* sessionKey = ClientServices::Connection()->GetSessionKey();
    SHA1_CONTEXT context;
    uint8_t digest[20];
    SHA1_Init(&context);
    SHA1_Update(&context, sessionKey, 40);
    SHA1_Update(&context, reinterpret_cast<const uint8_t*>("\x0Bz"), 2);
    SHA1_Final(digest, &context);

    CDynamicString url;
    url.SetCapacity(1024);
    url = FrameScript_GetText("ACCOUNT_MESSAGE_READ_URL", -1, GENDER_NOT_APPLICABLE);
    url += "?accountName=";
    url += accountName;
    url += "&sessionKeyHash=";

    for (int32_t i = 0; i < 20; i++) {
        url += static_cast<int32_t>(digest[i]);
    }

    url += "&messageId=";
    url += messageId;

    if (!OsURLDownload(url.m_buffer, &AccountMsgReadCallback, nullptr)) {
        return 0;
    }

    if (index >= 0 && index < this->m_count) {
        this->m_opened.m_data[index] = 1;
    }

    return 1;
}

CAccountMsgHeaders::~CAccountMsgHeaders() = default;

int32_t CAccountMsgHeaders::LoadHeaders() {
    if (this->m_eState == CKBPage::KBState_LoadInProgress || this->m_inQueue) {
        return 0;
    }

    char accountName[1280];
    accountName[0] = '\0';
    SStrCopy(accountName, ClientServices::GetAccountName(), sizeof(accountName));

    uint8_t* sessionKey = ClientServices::Connection()->GetSessionKey();
    SHA1_CONTEXT context;
    uint8_t digest[20];
    SHA1_Init(&context);
    SHA1_Update(&context, sessionKey, 40);
    SHA1_Update(&context, reinterpret_cast<const uint8_t*>("\x0Bz"), 2);
    SHA1_Final(digest, &context);

    CDynamicString url;
    url.SetCapacity(1024);
    url = FrameScript_GetText("ACCOUNT_MESSAGE_HEADERS_URL", -1, GENDER_NOT_APPLICABLE);
    url += "?accountName=";
    url += accountName;
    url += "&sessionKeyHash=";

    for (int32_t i = 0; i < 20; i++) {
        url += static_cast<int32_t>(digest[i]);
    }

    if (!OsURLDownload(url.m_buffer, &CKBPage::_LoadingCallback, this)) {
        this->m_eState = CKBPage::PAGE_STATE::DOWNLOAD_START_FAILED;
        return 0;
    }

    this->m_iterator.m_node = nullptr;
    this->m_count = 0;
    this->m_opened.Clear();
    this->_BeginLoading();
    return 1;
}

void CAccountMsgHeaders::_SendSuccessEvent() {
    if (!this->m_iterator.m_node) {
        this->_GetRoot(this->m_iterator);
        this->m_iterator.GoToFirstChild();
    }

    CKBIterator iterator = this->m_iterator;
    this->m_count = 0;
    iterator.GoToFirst();

    while (iterator.m_node) {
        this->m_count++;
        iterator.GoToNext();
    }

    this->m_opened.SetCount(this->m_count);

    iterator = this->m_iterator;
    iterator.GoToFirst();

    for (int32_t i = 0; i < this->m_count; i++) {
        iterator.GoTo(i);
        this->m_opened.m_data[i] = this->_GetInt(iterator.m_node, "opened");
    }

    if (CGlueMgr::AreScriptFunctionsLoaded()) {
        FrameScript_SignalEvent(GLUE_EVENT_ACCOUNT_MESSAGES_HEADERS_LOADED, nullptr);
    }
}

static int32_t Script_AccountMsg_GetNumTotalMsgs(lua_State* L) {
    if (!g_accountMsgHeaders.IsLoaded()) {
        luaL_error(L, "AccountMsg_GetNumTotalMsgs() failed because the headers are not loaded");
        return 0;
    }

    lua_pushnumber(L, g_accountMsgHeaders.m_count);
    return 1;
}

static int32_t Script_AccountMsg_GetHeaderSubject(lua_State* L) {
    if (!g_accountMsgHeaders.IsLoaded()) {
        luaL_error(L, "AccountMsg_GetHeaderSubject() failed because the headers are not loaded");
        return 0;
    }

    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: AccountMsg_GetHeaderSubject(number)");
        return 0;
    }

    double index = lua_tonumber(L, 1);

    if (index < 0.0 || index >= g_accountMsgHeaders.m_count) {
        luaL_error(L, "Usage: AccountMsg_GetHeaderSubject(number) failed because the number is out of range");
        return 0;
    }

    lua_pushstring(L, g_accountMsgHeaders.GetHeaderSubject(static_cast<int32_t>(index)));
    return 1;
}

static int32_t Script_AccountMsg_GetHeaderPriority(lua_State* L) {
    if (!g_accountMsgHeaders.IsLoaded()) {
        luaL_error(L, "AccountMsg_GetHeaderPriority() failed because the headers are not loaded");
        return 0;
    }

    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: AccountMsg_GetHeaderPriority(number)");
        return 0;
    }

    double index = lua_tonumber(L, 1);

    if (index < 0.0 || index >= g_accountMsgHeaders.m_count) {
        luaL_error(L, "Usage: AccountMsg_GetHeaderPriority(number) failed because the number is out of range");
        return 0;
    }

    lua_pushnumber(L, g_accountMsgHeaders.GetHeaderPriority(static_cast<int32_t>(index)));
    return 1;
}

static int32_t Script_AccountMsg_LoadBody(lua_State* L) {
    if (!g_accountMsgHeaders.IsLoaded()) {
        luaL_error(L, "AccountMsg_LoadBody() failed because the headers are not loaded");
        return 0;
    }

    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: AccountMsg_LoadBody(number)");
        return 0;
    }

    double index = lua_tonumber(L, 1);

    if (index < 0.0 || index >= g_accountMsgHeaders.m_count) {
        luaL_error(L, "Usage: AccountMsg_LoadBody(number) failed because the number is out of range");
        return 0;
    }

    if (!g_accountMsgBody.LoadBody(g_accountMsgHeaders.GetMessageId(static_cast<int32_t>(index)))) {
        luaL_error(L, "AccountMsg_LoadHeaders() failed");
        return 0;
    }

    return 0;
}

static int32_t Script_AccountMsg_GetBody(lua_State* L) {
    if (!g_accountMsgBody.IsLoaded()) {
        luaL_error(L, "AccountMsg_GetBody() failed because the body was not loaded");
        return 0;
    }

    if (!g_accountMsgBody.m_iterator.m_node) {
        g_accountMsgBody._GetRoot(g_accountMsgBody.m_iterator);
    }

    lua_pushstring(L, g_accountMsgBody._GetBodyString(g_accountMsgBody.m_iterator.m_node));
    return 1;
}

static int32_t Script_AccountMsg_GetNumUnreadMsgs(lua_State* L) {
    if (!g_accountMsgHeaders.IsLoaded()) {
        luaL_error(L, "AccountMsg_GetNumUnreadMsgs() failed because the headers are not loaded");
        return 0;
    }

    int32_t count = 0;

    for (int32_t i = 0; i < g_accountMsgHeaders.m_count; i++) {
        if (!g_accountMsgHeaders.m_opened.m_data[i]) {
            count++;
        }
    }

    lua_pushnumber(L, count);
    return 1;
}

static int32_t Script_AccountMsg_GetNumUnreadUrgentMsgs(lua_State* L) {
    if (!g_accountMsgHeaders.IsLoaded()) {
        luaL_error(L, "AccountMsg_GetNumUnreadMsgs() failed because the headers are not loaded");
        return 0;
    }

    lua_pushnumber(L, g_accountMsgHeaders.GetNumUnreadUrgentMsgs());
    return 1;
}

static int32_t Script_AccountMsg_GetIndexHighestPriorityUnreadMsg(lua_State* L) {
    if (!g_accountMsgHeaders.IsLoaded()) {
        luaL_error(L, "AccountMsg_GetHeaderSubject() failed because the headers are not loaded");
        return 0;
    }

    int32_t index = g_accountMsgHeaders.GetIndexHighestPriorityUnreadMsg();
    lua_pushnumber(L, index);
    lua_pushnumber(L, g_accountMsgHeaders.GetHeaderPriority(index));
    return 2;
}

static int32_t Script_AccountMsg_GetIndexNextUnreadMsg(lua_State* L) {
    if (!g_accountMsgHeaders.IsLoaded()) {
        luaL_error(L, "AccountMsg_GetHeaderSubject() failed because the headers are not loaded");
        return 0;
    }

    int32_t index = -1;

    if (lua_isnumber(L, 1)) {
        index = static_cast<int32_t>(lua_tonumber(L, 1));
    }

    int32_t next = g_accountMsgHeaders.GetIndexNextUnreadMsg(index);
    lua_pushnumber(L, next);
    lua_pushnumber(L, g_accountMsgHeaders.GetHeaderPriority(next));
    return 2;
}

static int32_t Script_AccountMsg_SetMsgRead(lua_State* L) {
    if (!g_accountMsgHeaders.IsLoaded()) {
        luaL_error(L, "AccountMsg_SetMsgRead() failed because the headers are not loaded");
        return 0;
    }

    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: AccountMsg_SetMsgRead(number)");
        return 0;
    }

    int32_t index = static_cast<int32_t>(lua_tonumber(L, 1));

    if (index < 0 || index >= g_accountMsgHeaders.m_count) {
        luaL_error(L, "Usage: AccountMsg_SetMsgRead(number) failed because the number is out of range");
        return 0;
    }

    if (!g_accountMsgHeaders.SetMsgRead(index)) {
        luaL_error(L, "Usage: AccountMsg_SetMsgRead(number) failed due to an URL error");
        return 0;
    }

    return 0;
}

static int32_t Script_AccountMsg_LoadHeaders(lua_State* L) {
    if (!g_accountMsgHeaders.LoadHeaders()) {
        luaL_error(L, "AccountMsg_LoadHeaders() failed");
        return 0;
    }

    return 0;
}

static FrameScript_Method s_scriptFunctions[] = {
    { "AccountMsg_LoadHeaders", &Script_AccountMsg_LoadHeaders },
    { "AccountMsg_GetNumTotalMsgs", &Script_AccountMsg_GetNumTotalMsgs },
    { "AccountMsg_GetNumUnreadMsgs", &Script_AccountMsg_GetNumUnreadMsgs },
    { "AccountMsg_GetNumUnreadUrgentMsgs", &Script_AccountMsg_GetNumUnreadUrgentMsgs },
    { "AccountMsg_GetIndexHighestPriorityUnreadMsg", &Script_AccountMsg_GetIndexHighestPriorityUnreadMsg },
    { "AccountMsg_GetIndexNextUnreadMsg", &Script_AccountMsg_GetIndexNextUnreadMsg },
    { "AccountMsg_GetHeaderSubject", &Script_AccountMsg_GetHeaderSubject },
    { "AccountMsg_GetHeaderPriority", &Script_AccountMsg_GetHeaderPriority },
    { "AccountMsg_LoadBody", &Script_AccountMsg_LoadBody },
    { "AccountMsg_GetBody", &Script_AccountMsg_GetBody },
    { "AccountMsg_SetMsgRead", &Script_AccountMsg_SetMsgRead },
};

void AccountMsg_RegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_scriptFunctions) / sizeof(s_scriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_scriptFunctions[i].name, s_scriptFunctions[i].method);
    }
}

void AccountMsg_UnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_scriptFunctions) / sizeof(s_scriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_scriptFunctions[i].name);
    }
}

CAccountMsgBody g_accountMsgBody;

CAccountMsgBody::~CAccountMsgBody() = default;

int32_t CAccountMsgBody::LoadBody(int32_t messageId) {
    if (this->m_eState == CKBPage::KBState_LoadInProgress || this->m_inQueue) {
        return 0;
    }

    char accountName[1280];
    accountName[0] = '\0';
    SStrCopy(accountName, ClientServices::GetAccountName(), sizeof(accountName));

    uint8_t* sessionKey = ClientServices::Connection()->GetSessionKey();
    SHA1_CONTEXT context;
    uint8_t digest[20];
    SHA1_Init(&context);
    SHA1_Update(&context, sessionKey, 40);
    SHA1_Update(&context, reinterpret_cast<const uint8_t*>("\x0Bz"), 2);
    SHA1_Final(digest, &context);

    CDynamicString url;
    url.SetCapacity(1024);
    url = FrameScript_GetText("ACCOUNT_MESSAGE_BODY_NO_READ_URL", -1, GENDER_NOT_APPLICABLE);
    url += "?accountName=";
    url += accountName;
    url += "&sessionKeyHash=";

    for (int32_t i = 0; i < 20; i++) {
        url += static_cast<int32_t>(digest[i]);
    }

    url += "&messageId=";
    url += messageId;

    if (!OsURLDownload(url.m_buffer, &CKBPage::_LoadingCallback, this)) {
        this->m_eState = CKBPage::PAGE_STATE::DOWNLOAD_START_FAILED;
        return 0;
    }

    this->m_iterator.m_node = nullptr;
    this->_BeginLoading();
    return 1;
}

void CAccountMsgBody::_SendSuccessEvent() {
    if (CGlueMgr::AreScriptFunctionsLoaded()) {
        FrameScript_SignalEvent(GLUE_EVENT_ACCOUNT_MESSAGES_BODY_LOADED, nullptr);
    }
}

void CAccountMsgBody::_SendFailureEvent() {
    this->m_iterator.m_node = nullptr;
}
