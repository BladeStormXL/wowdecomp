#include "game/extensions/Common.h"
#include "engine/platform/ProgressWindow.h"
#include "game/ecs/Ecs.h"
#include <memory>
#include <mutex>
#include <unordered_map>

// The table "progress": windows of the client that show how far a job of the DLL is, each known by a number.

namespace ExtensionTables {
    static RunningCalls s_running;

    struct Windows {
        std::mutex m_lock;
        std::unordered_map<ext_progress_handle, std::shared_ptr<ProgressWindow>> m_open;
        ext_progress_handle m_last = 0;
    };

    // Never destroyed: at a sudden end of the client the threads of its windows go with the process.
    static Windows& AllWindows() {
        static Windows* s_windows = new Windows();
        return *s_windows;
    }

    static std::shared_ptr<ProgressWindow> Find(ext_progress_handle handle) {
        Windows& windows = AllWindows();
        std::lock_guard<std::mutex> lock(windows.m_lock);
        auto found = windows.m_open.find(handle);
        return found != windows.m_open.end() ? found->second : nullptr;
    }

    static ext_progress_handle ApiOpen(const ext_progress_desc* desc) {
        RunningCalls::Scope running(s_running);

        if (!Serving() || !desc || desc->struct_size < sizeof(ext_progress_desc) || (desc->flags & ~(EXT_PROGRESS_CANCEL | EXT_PROGRESS_NO_TOTAL))) {
            return 0;
        }

        try {
            auto text = [](const char* bytes) { return std::string(bytes ? bytes : ""); };
            auto window = std::make_shared<ProgressWindow>(ProgressWindow::Description {
                .title = text(desc->title),
                .message = text(desc->message),
                .cancelLabel = text(desc->cancel_label),
                .total = desc->total,
                .canCancel = (desc->flags & EXT_PROGRESS_CANCEL) != 0,
                .noTotal = (desc->flags & EXT_PROGRESS_NO_TOTAL) != 0,
            });

            if (!window->Shown()) {
                return 0;
            }

            Windows& windows = AllWindows();
            std::lock_guard<std::mutex> lock(windows.m_lock);

            // The tables may have stopped meanwhile: ProgressForget, which holds the same lock, has not seen this window.
            if (!Serving()) {
                return 0;
            }

            windows.m_open.emplace(++windows.m_last, std::move(window));
            return windows.m_last;
        } catch (const std::exception&) {
            return 0;
        }
    }

    static int ApiUpdate(ext_progress_handle handle, uint32_t current, uint32_t total, const char* message) {
        RunningCalls::Scope running(s_running);

        const std::shared_ptr<ProgressWindow> window = Serving() ? Find(handle) : nullptr;

        if (!window) {
            return 0;
        }

        try {
            window->Update(current, total, message);
        } catch (const std::exception&) {
            // Without memory for its text the window shows what it had.
        }

        return 1;
    }

    static int ApiIsCancelled(ext_progress_handle handle) {
        RunningCalls::Scope running(s_running);

        const std::shared_ptr<ProgressWindow> window = Serving() ? Find(handle) : nullptr;
        return window && window->Cancelled();
    }

    static int ApiClose(ext_progress_handle handle) {
        RunningCalls::Scope running(s_running);

        std::shared_ptr<ProgressWindow> window;

        {
            Windows& windows = AllWindows();
            std::lock_guard<std::mutex> lock(windows.m_lock);
            auto found = windows.m_open.find(handle);

            if (found == windows.m_open.end()) {
                return 0;
            }

            window = std::move(found->second);
            windows.m_open.erase(found);
        }

        // Out of the lock: it waits for the window's thread. An update that still runs keeps what it writes to.
        window->Close();
        return 1;
    }

    void ProgressForget() {
        StopServing();
        std::unordered_map<ext_progress_handle, std::shared_ptr<ProgressWindow>> open;

        {
            Windows& windows = AllWindows();
            std::lock_guard<std::mutex> lock(windows.m_lock);
            open.swap(windows.m_open);
        }

        for (auto& [handle, window] : open) {
            window->Close();
        }

        if (!s_running.End()) {
            Ecs::ExtensionHostKeepLoaded("the extension host is still inside a call of the table \"progress\" on another thread: left loaded");
        }
    }

    const ext_progress_api g_progress = {
        sizeof(ext_progress_api),
        EXT_PROGRESS_VERSION,
        ApiOpen,
        ApiUpdate,
        ApiIsCancelled,
        ApiClose,
    };
}
