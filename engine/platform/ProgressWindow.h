#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

/**
 * A window that shows how far a job is, made of the standard controls of the system: a message, a bar and a cancel button. It
 * lives on a thread of its own: it answers whatever the job does, and needs neither the game's window nor its messages. All
 * texts are UTF-8.
 *
 * The player may cancel, by the button or the title bar, when the job allows it: the button turns grey and the window stays
 * until the job closes it. While the game has a window it takes no focus, and it stays above a game that fills the screen.
 *
 * All members may be called from any thread, the destructor excepted.
 */
class ProgressWindow {
    public:
    struct Description {
        /// Empty: the game's name.
        std::string title;
        /// Above the bar, four lines at most: the rest is cut.
        std::string message;
        /// Of the cancel button; empty: "Cancel", in French on a French system.
        std::string cancelLabel;
        /// The steps of the job; 0 when they are not known yet: the bar fills over and over.
        uint32_t total = 0;
        /// Without it the button is grey and the one of the title bar does nothing.
        bool canCancel = false;
        /// The bar never has a total, whatever Update says.
        bool noTotal = false;
        /// No window before this many milliseconds, nor when the rest of the job should take less. 0: at once.
        uint32_t delay = 0;
    };

    /**
     * Without a delay it returns once the window exists, or cannot be made.
     */
    explicit ProgressWindow(const Description& description);
    ProgressWindow(const ProgressWindow&) = delete;
    ProgressWindow& operator=(const ProgressWindow&) = delete;
    /// Closes the window.
    ~ProgressWindow();

    /// True once there was a window.
    bool Shown() const;
    /// True once the player asked to stop the job.
    bool Cancelled() const;

    /**
     * What the window shows from its next picture on.
     *
     * @param total  0: not known
     * @param message  null to leave the text as it is
     */
    void Update(uint32_t done, uint32_t total, const char* message);

    /**
     * Closes the window and returns once it is gone. Again: nothing.
     */
    void Close();

    private:
    class Window;

    std::unique_ptr<Window> m_window;
};
