#include "game/network/battlenet/BattlenetProtocol.h"
#include <cstring>

BSN::Protocol::Protocol Protocol::s_protocol(Protocol::s_bytecode, sizeof(Protocol::s_bytecode), Protocol::s_codeInfo, sizeof(Protocol::s_codeInfo) / sizeof(Protocol::s_codeInfo[0]));

BSN::AsciiString<63> Battlenet::Event::AuthModule::RequestGameAccount("RequestGameAccount");

BSN::AsciiString<63> Battlenet::Event::AuthModule::RequestSurveyInfo("RequestSurveyInfo");

BSN::AsciiString<63> Battlenet::Event::AuthModule::FinalizeMatrixCard("FinalizeMatrixCard");

BSN::AsciiString<63> Battlenet::Event::AuthModule::RequestToken("RequestToken");

BSN::AsciiString<63> Battlenet::Event::AuthModule::CommitMatrixCard("CommitMatrixCard");

BSN::AsciiString<63> Battlenet::Event::AuthModule::SurveyDialogComplete("SurveyDialogComplete");

BSN::AsciiString<63> Battlenet::Event::AuthModule::RequestMatrixCard("RequestMatrixCard");

BSN::AsciiString<63> Battlenet::Event::AuthModule::DisplayAgreement("DisplayAgreement");

BSN::AsciiString<63> Battlenet::Event::AuthModule::RequestVirtualKeypadPIN("RequestVirtualKeypadPIN");

BSN::AsciiString<63> Battlenet::Event::AuthModule::EnterMatrixCard("EnterMatrixCard");

BSN::AsciiString<63> Battlenet::Event::AuthModule::ClearGameAccounts("ClearGameAccounts");

BSN::AsciiString<63> Battlenet::Event::AuthModule::RevertMatrixCard("RevertMatrixCard");

BSN::AsciiString<63> Battlenet::Event::AuthModule::RequestPassword("RequestPassword");

BSN::AsciiString<63> Battlenet::Event::AuthModule::AddGameAccount("AddGameAccount");

BSN::AsciiString<63> Battlenet::Event::AuthModule::ShowSurveyDialog("ShowSurveyDialog");

BSN::AsciiString<63> Battlenet::Event::AuthModule::AcceptAgreement("AcceptAgreement");

BSN::FourCC Battlenet::Program::WOW("WoW");

Battlenet::Presence::FieldVal::FieldVal() {
    this->tag = Battlenet::Presence::FIELDVAL_NONE;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Friends::FriendInvite& Battlenet::Friends::FriendInvite::operator=(const FriendInvite& other) {
    this->m_presenceId = other.m_presenceId;
    this->m_message = other.m_message;
    this->unk_0210 = other.unk_0210;
    this->m_time = other.m_time;
    return *this;
}

Battlenet::Authentication::ModuleParam::ModuleParam() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Authentication::Request::Request() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Authentication::Response::Response() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Service::State::State() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Realm::InfoUpdate::InfoUpdate() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Realm::Request::Request() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Realm::List::List() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Realm::JoinResponse::JoinResponse() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Realm::Response::Response() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Event::Creep::Portal::Portal() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Event::Creep::Invoke::Invoke() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Event::Larva::Invoke::Invoke() {
    this->tag = -1;
    memset(this->m_value, 0, sizeof(this->m_value));
}

Battlenet::Authentication::Settings::Settings() {
    this->m_seedLength = 0;
    this->m_program.m_value = 0;
    this->m_platform.m_value = 0;
    this->m_locale.m_value = 0;
    this->m_systemLocale.m_value = 0;
    this->m_components.m_count = 0;

    for (int32_t i = 0; i < 63; i++) {
        this->m_components.m_data[i].m_program.m_value = 0;
        this->m_components.m_data[i].m_platform.m_value = 0;
    }
}

int32_t ProtocolHard::TypeInfoOf<Battlenet::IP4::AddressPort>::Encode(const Battlenet::IP4::AddressPort& value, BSN::Hard::Encoder& encoder) {
    int32_t result = encoder.PutAlignedData(4, value.m_address);

    if (result) {
        return result;
    }

    return encoder.PutAlignedData(2, value.m_port);
}

int32_t ProtocolHard::TypeInfoOf<Battlenet::IP4::AddressPort>::Decode(Battlenet::IP4::AddressPort& value, BSN::Hard::Decoder& decoder) {
    int32_t result = decoder.GetAlignedData(4, value.m_address);

    if (result) {
        return result;
    }

    return decoder.GetAlignedData(2, value.m_port);
}

int32_t ProtocolHard::TypeInfoOf<Battlenet::IP4::AddressPort>::Encode(const Battlenet::IP4::AddressPort& value, BSN::Hard::SizeEncoder& encoder) {
    encoder.m_size = ((((encoder.m_size + 7) & ~7u) + 32) & ~7u) + 16;
    return BSN::CODEC_VALID;
}

int32_t ProtocolHard::TypeInfoOf<Battlenet::Client::DNSInfo>::Encode(const Battlenet::Client::DNSInfo& value, BSN::Hard::Encoder& encoder) {
    uint32_t count = value.m_addresses.m_count;

    if (count > 0x7F) {
        return BSN::CODEC_INVALID;
    }

    int32_t result = encoder.PutBits(7, count);

    if (result) {
        return result;
    }

    for (uint32_t i = 0; i < count; i++) {
        result = encoder.PutAlignedData(4, value.m_addresses.m_data[i].m_value);

        if (result) {
            return result;
        }
    }

    uint32_t length = value.m_name.m_length;

    if (length > 0xFF) {
        return BSN::CODEC_INVALID;
    }

    result = encoder.PutBits(8, length);

    if (result) {
        return result;
    }

    return encoder.PutAlignedData(length, reinterpret_cast<const uint8_t*>(value.m_name.m_data));
}

int32_t ProtocolHard::TypeInfoOf<Battlenet::Client::DNSInfo>::Encode(const Battlenet::Client::DNSInfo& value, BSN::Hard::SizeEncoder& encoder) {
    uint32_t count = value.m_addresses.m_count;

    if (count > 0x7F) {
        return BSN::CODEC_INVALID;
    }

    encoder.m_size += 7;

    for (; count; count--) {
        encoder.m_size = ((encoder.m_size + 7) & ~7u) + 32;
    }

    uint32_t length = value.m_name.m_length;

    if (length > 0xFF) {
        return BSN::CODEC_INVALID;
    }

    encoder.m_size += 8;
    encoder.m_size = ((encoder.m_size + 7) & ~7u) + 8 * length;
    return BSN::CODEC_VALID;
}

int32_t ProtocolHard::TypeInfoOf<Battlenet::Authentication::Component>::Encode(const Battlenet::Authentication::Component& value, BSN::Hard::Encoder& encoder) {
    int32_t result = encoder.PutUInt32(value.m_program.m_value);

    if (result) {
        return result;
    }

    result = encoder.PutUInt32(value.m_platform.m_value);

    if (result) {
        return result;
    }

    return encoder.PutBits(32, value.m_version);
}

int32_t ProtocolHard::TypeInfoOf<Battlenet::Authentication::Settings>::Encode(const Battlenet::Authentication::Settings& value, BSN::Hard::Encoder& encoder) {
    uint32_t seedLength = value.m_seedLength;

    if (seedLength > 0x3FF) {
        return BSN::CODEC_INVALID;
    }

    int32_t result = encoder.PutBits(10, seedLength);

    if (result) {
        return result;
    }

    result = encoder.PutAlignedData(seedLength, value.m_seed);

    if (result) {
        return result;
    }

    result = encoder.PutUInt32(value.m_program.m_value);

    if (result) {
        return result;
    }

    result = encoder.PutUInt32(value.m_platform.m_value);

    if (result) {
        return result;
    }

    result = encoder.PutUInt32(value.m_locale.m_value);

    if (result) {
        return result;
    }

    result = encoder.PutUInt32(value.m_systemLocale.m_value);

    if (result) {
        return result;
    }

    uint32_t componentCount = value.m_components.m_count;

    if (componentCount > 0x3F) {
        return BSN::CODEC_INVALID;
    }

    result = encoder.PutBits(6, componentCount);

    if (result) {
        return result;
    }

    for (uint32_t i = 0; i < componentCount; i++) {
        result = ProtocolHard::TypeInfoOf<Battlenet::Authentication::Component>::Encode(value.m_components.m_data[i], encoder);

        if (result) {
            return result;
        }
    }

    return BSN::CODEC_VALID;
}

int32_t ProtocolHard::TypeInfoOf<Battlenet::Authentication::Settings>::Encode(const Battlenet::Authentication::Settings& value, BSN::Hard::SizeEncoder& encoder) {
    uint32_t seedLength = value.m_seedLength;

    if (seedLength > 0x3FF) {
        return BSN::CODEC_INVALID;
    }

    encoder.m_size += 10;
    encoder.m_size = ((encoder.m_size + 7) & ~7u) + 8 * seedLength + 128;

    uint32_t componentCount = value.m_components.m_count;

    if (componentCount > 0x3F) {
        return BSN::CODEC_INVALID;
    }

    encoder.m_size += 6;

    for (uint32_t i = 0; i < componentCount; i++) {
        encoder.m_size += 64;
        encoder.m_size += 32;
    }

    return BSN::CODEC_VALID;
}
