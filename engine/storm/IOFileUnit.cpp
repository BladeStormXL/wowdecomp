#include "engine/storm/IOFileUnit.h"

namespace Storm {

void IORefcount::Release() {
    IORefcount* refcount = this;

    do {
        IORefcount* next = refcount->m_refcount;

        if (--refcount->m_count == 0) {
            delete refcount;
        }

        refcount = next;
    } while (refcount);
}

}
