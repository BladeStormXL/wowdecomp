#ifndef WOW_SOURCE_WOWSERVICES_LOGIN_H
#define WOW_SOURCE_WOWSERVICES_LOGIN_H

#include <cstddef>
#include <cstdint>
#include "game/network/login/Grunt.h"
#include "game/network/login/Types.h"

class CDataStore;
struct LoginData;
class LoginResponse;

extern const char* g_LoginStateStringNames[18];
extern const char* g_LoginResultStringNames[41];

class Login : public Grunt::ClientResponse {
    public:
    // m_logonStatus values. Names inferred: Logon sets PENDING, a successful
    // logon result sets SUCCESS, failures and disconnects set FAILED, and Wait
    // spins while PENDING.
    enum LOGON_STATUS : int32_t {
        LOGON_STATUS_PENDING = -1,
        LOGON_STATUS_SUCCESS = 0,
        LOGON_STATUS_FAILED = 1,
    };

    static uint32_t s_fourCCprogramID;

    bool m_online;
    bool m_loggedOn;
    uint8_t unused_0006[2];
    int32_t m_logonStatus; // LOGON_STATUS
    bool m_reconnect;
    char m_username [1280];
    char m_rawUsername [1280];
    char unused_0A0D [1280];
    uint8_t unused_0F0D[3];
    char* m_password;
    uint8_t m_sessionKey [40];
    uint32_t unused_0F3C;
    uint64_t m_fileSize;
    uint8_t m_fileMD5 [16];
    char m_fileName [260];
    uint8_t m_pinFailures;
    uint8_t m_pinKeyMap [11];
    uint32_t unused_1068 [13];
    bool m_matrixEnabled;
    uint8_t m_matrixWidth;
    uint8_t m_matrixHeight;
    uint8_t m_matrixMinDigitCount;
    uint8_t m_matrixMaxDigitCount;
    uint8_t m_matrixChallengeCount;
    bool m_matrixFlipCoords;
    uint8_t unused_10A3[1];
    uint32_t* m_matrixData;
    uint32_t unused_10A8 [4];
    uint64_t m_matrixSeed;
    uint32_t unused_10C0 [5];
    bool m_tokenRequired;
    uint8_t unused_10D5;
    uint8_t unused_10D6 [17];
    uint8_t unused_10E7[1];
    uint32_t unused_10E8;
    LoginResponse* m_loginResponse;

    bool OnlineIdle() override;
    bool GetCdKeys(Grunt::CdKey& cdKey) override;
    void GetFileStatus(const char* fileName, uint64_t size, const uint8_t* md5) override;
    void FileData(const uint8_t* data, uint32_t size) override;
    void RealmListResult(CDataStore* msg) override;
    virtual void GetRealmList() = 0;
    virtual void Reconnect() = 0;
    virtual void Logon(const char* loginServer, const char* portal) = 0;
    virtual int32_t Wait(const char* message, LoginData& loginData) = 0;
    virtual void ProveVersion(const uint8_t* versionChecksum) = 0;
    virtual void FileAccept(bool accept, uint64_t offset) = 0;
    virtual void FileComplete(bool success) = 0;
    virtual int32_t GetSurveyId() = 0;
    virtual void SendSurveyData(uint16_t size, uint8_t* data) = 0;
    virtual void SendSurveyFailed() = 0;
    virtual bool IsReconnect();
    virtual bool IsLoggedOn();
    virtual void Logoff() = 0;
    virtual const uint8_t* GetKeyMap() = 0;
    virtual void EnterPIN(int32_t count, uint8_t* digits) = 0;
    virtual void EnterMatrix(uint8_t value) = 0;
    virtual void RevertMatrix() = 0;
    virtual void CommitMatrix() = 0;
    virtual void FinalizeMatrix() = 0;
    virtual bool GetMatrixInfo(uint32_t* width, uint32_t* height, uint32_t* minDigits, uint32_t* maxDigits, bool* flipCoords, uint32_t* challengeCount) = 0;
    virtual bool GetMatrixCoordinates(uint32_t index, uint32_t* x, uint32_t* y) = 0;
    virtual void EnterToken(const char* token) = 0;
    virtual bool IsTrialAccount() = 0;
    virtual bool IsGMAccount() = 0;
    virtual bool IsProPassAccount() = 0;
    virtual void Update() = 0;
    virtual void Init(LoginResponse* loginResponse) = 0;
    virtual ~Login();
    virtual void JoinRealm(uint32_t region, uint32_t battlegroup, uint32_t id) = 0;
    virtual LOGIN_SERVER_TYPE GetLoginServerType() = 0;

    Login();
    void SetLogonCreds(const char* accountName, const char* password);
    void SetRawAccountName(const char* accountName);
};

#endif
