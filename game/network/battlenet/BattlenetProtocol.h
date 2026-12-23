#ifndef WOW_SOURCE_BATTLENET_BATTLENETPROTOCOL_H
#define WOW_SOURCE_BATTLENET_BATTLENETPROTOCOL_H

#include <cstddef>
#include <cstdint>
#include "game/network/battlenet/Battlenet.h"
#include "game/network/battlenet/bsn/Encoder.h"
#include "game/network/battlenet/bsn/Protocol.h"

namespace Battlenet {
namespace Authentication {
struct Component {
    BSN::FourCC m_program;
    BSN::FourCC m_platform;
    uint32_t m_version;
};

struct Settings {
    uint32_t m_seedLength;
    uint8_t m_seed[1024];
    BSN::FourCC m_program;
    BSN::FourCC m_platform;
    BSN::FourCC m_locale;
    BSN::FourCC m_systemLocale;
    BSN::Array<Component, 63> m_components;

    Settings();
};

struct ModuleParam : public BSN::Choice {
    union {
        BSN::String<256> m_string;
        uint32_t m_int;
        uint8_t m_value[0x40C];
    };

    ModuleParam();
};

struct ModuleMessage {
    uint32_t m_moduleId;
    BSN::AsciiString<63> m_name;
    BSN::Array<ModuleParam, 4> m_params;
};

struct ModuleRequest {
    BSN::AsciiString<63> m_name;
    uint32_t m_moduleId;
    BSN::Array<ModuleParam, 4> m_params;
};

struct Complete {
    uint8_t unused_0000[284];
    BSN::AsciiString<39> m_accountName;
    uint32_t m_accountFlags;
    uint32_t m_accountFlags2;
};

struct Failure {
    uint16_t m_error;
};

struct Request : public BSN::Choice {
    union {
        BSN::AsciiString<320> m_logon;
        ModuleMessage m_module;
        uint8_t m_value[0x108C];
    };

    Request();
};

struct Response : public BSN::Choice {
    union {
        ModuleRequest m_module;
        Complete m_complete;
        Failure m_failure;
        uint8_t m_value[0x108C];
    };

    Response();
};
}

namespace Service {
struct State : public BSN::Choice {
    union {
        uint32_t m_recovered;
        uint8_t m_value[0x4];
    };

    State();
};
}

namespace Realm {
struct Address {
    uint8_t m_region;
    uint8_t m_battlegroup;
    uint32_t m_id;
};

struct CharacterCount {
    uint8_t m_region;
    uint8_t m_battlegroup;
    uint32_t m_id;
    uint16_t m_count;
};

struct Build {
    BSN::AsciiString<23> m_version;
    uint32_t m_build;
    IP4::AddressPort m_address;
};

struct Info {
    uint8_t m_flags;
    BSN::String<255> m_name;
    uint32_t m_type;
    uint32_t m_category;
    uint32_t m_otherFlags;
    float m_population;
    BSN::Optional<Build> m_build;
};

struct InfoUpdate : public BSN::Choice {
    union {
        Info m_info;
        uint8_t m_value[0x448];
    };

    InfoUpdate();
};

struct Update {
    uint8_t m_region;
    uint8_t m_battlegroup;
    uint32_t m_id;
    InfoUpdate m_info;
};

struct ListRequest {
    bool m_subscribe;
    uint32_t unk_0004;
    uint32_t unk_0008;
};

struct Request : public BSN::Choice {
    union {
        ListRequest m_list;
        BSN::Optional<Address> m_join;
        uint8_t m_value[0xC];
    };

    Request();
};

struct List : public BSN::Choice {
    union {
        BSN::Array<CharacterCount, 64> m_characterCounts;
        uint8_t m_value[0x304];
    };

    List();
};

struct JoinInfo {
    BSN::FixedArray<uint8_t, 40> m_sessionKey;
    IP4::AddressPort m_address;
};

struct JoinResponse : public BSN::Choice {
    union {
        JoinInfo m_info;
        uint32_t m_error;
        uint8_t m_value[0x30];
    };

    JoinResponse();
};

struct Response : public BSN::Choice {
    union {
        Update m_update;
        List m_list;
        JoinResponse m_join;
        uint8_t m_value[0x454];
    };

    Response();
};
}

namespace Program {
extern BSN::FourCC WOW;
}

namespace Toon {
struct FullName {
    static const BSN::FourCC s_default_programId;
    static const BSN::String<25> s_default_name;

    static void SetDefault_region(uint8_t& value);
    static void SetDefault_programId(BSN::FourCC& value);
    static void SetDefault_realm(uint32_t& value);
    static void SetDefault_name(BSN::String<25>& value);

    uint8_t m_region;
    BSN::FourCC m_program;
    uint32_t m_realm;
    BSN::String<25> m_name;
};
}

namespace Presence {
struct AccountName {
    BSN::String<32> m_givenName;
    BSN::String<32> m_surname;
};

// FieldVal choice tags, named after the union member each one selects
// (inferred names).
enum FIELDVAL_TAG : int32_t {
    FIELDVAL_NONE         = -1,
    FIELDVAL_UNKNOWN_1    = 1, // byte read through m_bool: online state, faction, level
    FIELDVAL_FOURCC       = 5,
    FIELDVAL_INT          = 6,
    FIELDVAL_BOOL         = 11,
    FIELDVAL_STRING       = 13,
    FIELDVAL_TOON_NAME    = 17,
    FIELDVAL_ACCOUNT_NAME = 18,
};

struct FieldVal : public BSN::Choice {
    union {
        bool m_bool;
        BSN::FourCC m_fourCC;
        int32_t m_int;
        BSN::String<127> m_string;
        Toon::FullName m_toonName;
        AccountName m_accountName;
        uint8_t m_value[0x208];
    };

    FieldVal();
};

struct FieldUpdate {
    uint32_t m_presenceId;
    uint32_t m_field;
    FieldVal m_value;
};

struct BlockList {
    BSN::Array<uint32_t, 100> m_accounts;
    BSN::Array<uint32_t, 100> m_toons;
};
}

namespace Chat {
struct MemberList {
    BSN::Array<uint32_t, 12> m_members;
};
}

namespace Friends {
struct FriendInvite {
    uint32_t m_presenceId;
    BSN::Optional<BSN::String<127>> m_message;
    uint8_t unk_0210;
    int32_t m_time;

    FriendInvite& operator=(const FriendInvite& other);
};

struct FriendInviteContainer {
    BSN::Array<FriendInvite, 100> m_invites;
};

class FriendList {
    public:
    BSN::Array<uint32_t, 100> m_friends;
    BSN::Array<uint32_t, 100> unused_0194;
};

struct FriendsOfFriendList {
    uint32_t m_presenceId;
    BSN::Array<uint32_t, 100> m_friends;
};
}

namespace Event {
namespace Creep {
struct Portal : public BSN::Choice {
    union {
        BSN::AsciiString<31> m_portal;
        uint8_t m_value[0x24];
    };

    Portal();
};

struct Logoff {
    uint32_t unused_0000[3];
};

struct Invoke : public BSN::Choice {
    union {
        Authentication::Request m_authentication;
        Realm::Request m_realm;
        Logoff m_logoff;
        Portal m_portal;
        uint8_t m_value[0xBEFF0];
    };

    Invoke();
};
}

namespace Larva {
struct Invoke : public BSN::Choice {
    union {
        Authentication::Response m_authentication;
        Service::State m_service;
        Realm::Response m_realm;
        uint8_t m_value[0x27124];
    };

    Invoke();
};
}

namespace Update {
struct Invoke {
    BSN::FourCC m_program;
    BSN::FourCC m_component;
    BSN::AsciiString<255> m_patch;
    uint32_t unk_010C;
};
}

namespace AuthModule {
extern BSN::AsciiString<63> RequestGameAccount;
extern BSN::AsciiString<63> ShowSurveyDialog;
extern BSN::AsciiString<63> FinalizeMatrixCard;
extern BSN::AsciiString<63> RequestToken;
extern BSN::AsciiString<63> CommitMatrixCard;
extern BSN::AsciiString<63> SurveyDialogComplete;
extern BSN::AsciiString<63> RequestMatrixCard;
extern BSN::AsciiString<63> AcceptAgreement;
extern BSN::AsciiString<63> RequestVirtualKeypadPIN;
extern BSN::AsciiString<63> EnterMatrixCard;
extern BSN::AsciiString<63> ClearGameAccounts;
extern BSN::AsciiString<63> RevertMatrixCard;
extern BSN::AsciiString<63> RequestPassword;
extern BSN::AsciiString<63> AddGameAccount;
extern BSN::AsciiString<63> RequestSurveyInfo;
extern BSN::AsciiString<63> DisplayAgreement;
}
}
}

class Protocol {
    public:
    template <class T>
    struct TypeIdOf;

    static const uint8_t s_bytecode[0x2CA4E];
    static const void* const s_codeInfo[0x28D9];
    static BSN::Protocol::Protocol s_protocol;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Event::Header> {
    static const uint32_t s_typeId = 3037;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Event::Creep::Invoke> {
    static const uint32_t s_typeId = 1137;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Event::Larva::Invoke> {
    static const uint32_t s_typeId = 1672;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Event::Update::Invoke> {
    static const uint32_t s_typeId = 2901;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Chat::MemberList> {
    static const uint32_t s_typeId = 466;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Friends::FriendInvite> {
    static const uint32_t s_typeId = 3086;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Presence::FieldVal> {
    static const uint32_t s_typeId = 3329;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Presence::BlockList> {
    static const uint32_t s_typeId = 3368;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Presence::FieldUpdate> {
    static const uint32_t s_typeId = 3364;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Toon::FullName> {
    static const uint32_t s_typeId = 371;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Friends::FriendsOfFriendList> {
    static const uint32_t s_typeId = 3105;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Friends::FriendInviteContainer> {
    static const uint32_t s_typeId = 3092;
};

template <>
struct Protocol::TypeIdOf<Battlenet::Friends::FriendList> {
    static const uint32_t s_typeId = 3097;
};

class ProtocolHard {
    public:
    template <class T>
    struct TypeInfoOf;
};

template <>
struct ProtocolHard::TypeInfoOf<Battlenet::IP4::AddressPort> {
    static int32_t Encode(const Battlenet::IP4::AddressPort& value, BSN::Hard::Encoder& encoder);
    static int32_t Encode(const Battlenet::IP4::AddressPort& value, BSN::Hard::SizeEncoder& encoder);
    static int32_t Decode(Battlenet::IP4::AddressPort& value, BSN::Hard::Decoder& decoder);
};

template <>
struct ProtocolHard::TypeInfoOf<Battlenet::Client::DNSInfo> {
    static int32_t Encode(const Battlenet::Client::DNSInfo& value, BSN::Hard::Encoder& encoder);
    static int32_t Encode(const Battlenet::Client::DNSInfo& value, BSN::Hard::SizeEncoder& encoder);
};

template <>
struct ProtocolHard::TypeInfoOf<Battlenet::Authentication::Component> {
    static int32_t Encode(const Battlenet::Authentication::Component& value, BSN::Hard::Encoder& encoder);
};

template <>
struct ProtocolHard::TypeInfoOf<Battlenet::Authentication::Settings> {
    static int32_t Encode(const Battlenet::Authentication::Settings& value, BSN::Hard::Encoder& encoder);
    static int32_t Encode(const Battlenet::Authentication::Settings& value, BSN::Hard::SizeEncoder& encoder);
};

#endif
