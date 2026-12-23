#ifndef WOW_SOURCE_BATTLENET_TUMOR_TUMORMANAGER_H
#define WOW_SOURCE_BATTLENET_TUMOR_TUMORMANAGER_H

#include <cstddef>
#include <cstdint>
#include "game/network/battlenet/BattlenetMap.h"
#include "game/network/battlenet/GeneralFunction.h"
#include "game/network/battlenet/tumor/Tumor.h"

namespace Battlenet {
class Tendril;

namespace Authentication {
struct Settings;
}

typedef void (*EnumFunctionsCallback)(void* param, const char* name, GeneralFunction::Function func, void* funcParam);

class TumorManager {
    public:
    static TumorManager* Create(Application& application, const Authentication::Settings& settings);

    EventRouter* m_eventAdapter;
    Tendril* m_tendrils[20];
    Tumor m_tumor;
    uint32_t m_tendrilId;

    virtual void RegisterFunction(const char* name, GeneralFunction::Function func, void* param) = 0;
    virtual void UnregisterFunction(const char* name, GeneralFunction::Function func, void* param) = 0;
    virtual void EnumFunctions(EnumFunctionsCallback callback, void* param) = 0;
    virtual GeneralFunction::Arg CallFunction(const char* name, int32_t argc, GeneralFunction::Arg* args) = 0;
    virtual Tumor* GetTumor();
    virtual void SendEvent(uint8_t eventType, const uint32_t& adapter, const BSN::EncodedObject* data);
    virtual void SendEvent(uint8_t eventType, const BSN::FourCC& eventId, const BSN::EncodedObject* data);
    virtual ~TumorManager();

    TumorManager(Application& application);
    void AddTendril(Tendril* tendril);
    void DestroyTendrils();
    template <class T, class P>
    void SendEvent(const BSN::FourCC& eventId, const T& data);
};

class TumorManagerImplementation : public TumorManager {
    public:
    struct FunctionEntry {
        GeneralFunction::Function m_func;
        void* m_param;
    };

    Map<FunctionEntry> m_functions;

    void RegisterFunction(const char* name, GeneralFunction::Function func, void* param) override;
    void UnregisterFunction(const char* name, GeneralFunction::Function func, void* param) override;
    void EnumFunctions(EnumFunctionsCallback callback, void* param) override;
    GeneralFunction::Arg CallFunction(const char* name, int32_t argc, GeneralFunction::Arg* args) override;
    ~TumorManagerImplementation() override;

    TumorManagerImplementation(Application& application);
};

GeneralFunction::Arg TumorManagerSendEvent(void* param, int32_t argc, const GeneralFunction::Arg* args);
void TumorManagerRegisterFunction(void* param, const char* name, GeneralFunction::Function func, void* funcParam);

namespace Event {
extern BSN::FourCC CREEP;
extern BSN::FourCC APP;
extern BSN::FourCC DATAGRAM_CONNECTION_ACK;
extern BSN::FourCC S2_LOBBY;
extern BSN::FourCC COMSAT_UPDATE;
extern BSN::FourCC TO_UI;
extern BSN::FourCC COMSAT_STATE;
extern BSN::FourCC FROM_UI;
extern BSN::FourCC DATAGRAM_CONNECTION_INIT;
}
}

template <class T, class P>
void Battlenet::TumorManager::SendEvent(const BSN::FourCC& eventId, const T& data) {
    BSN::BSNEncodedObjectPtr<T, P, 1> object(&data);
    object.IncRef();
    this->SendEvent(Event::EVENT_TYPE_CREEP, eventId, &object);
}

#endif
