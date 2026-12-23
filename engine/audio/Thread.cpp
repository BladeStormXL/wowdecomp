#include "engine/audio/Thread.h"

#if defined(_WIN32)
#include <windows.h>
#include <avrt.h>
#endif

#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#define AUDIO_HAS_MXCSR 1
#endif

namespace audio::detail {

MixingThreadScope::MixingThreadScope(bool raisePriority) {
#if defined(_WIN32)
    if (raisePriority) {
        DWORD index = 0;
        m_task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &index);
        if (m_task) {
            m_priority = "sound class";
        } else {
            m_oldPriority = GetThreadPriority(GetCurrentThread());
            m_raised = SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST) != 0;
            if (m_raised) {
                m_priority = "high priority";
            }
        }
    }
#else
    (void)raisePriority;
#endif
#if defined(AUDIO_HAS_MXCSR)
    // Flush to zero and denormals are zero: part of every processor of this family.
    m_oldControl = _mm_getcsr();
    _mm_setcsr(m_oldControl | 0x8040u);
#endif
}

MixingThreadScope::~MixingThreadScope() {
#if defined(AUDIO_HAS_MXCSR)
    _mm_setcsr(m_oldControl);
#endif
#if defined(_WIN32)
    if (m_task) {
        AvRevertMmThreadCharacteristics(m_task);
    } else if (m_raised) {
        SetThreadPriority(GetCurrentThread(), m_oldPriority);
    }
#endif
}

void raiseToDevicePriority() {
#if defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#endif
}

}
