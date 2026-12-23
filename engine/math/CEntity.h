#pragma once

// 12213 RTTI: root of NTempest::CMemBlock. The 0.5.3 vtable holds only the
// destructor.
class CEntity {
    public:
    virtual ~CEntity() = default;
};
