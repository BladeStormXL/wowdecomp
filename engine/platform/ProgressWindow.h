#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

/**
 * A window that shows how far a job is, in the colours and the font of the system: a heading, a message, a bar, a line under
 * the bar and a cancel button, each optional but the bar. It lives and is drawn on a thread of its own: it answers whatever
 * the job does, and needs neither the game's window nor its messages. All texts are UTF-8.
 *
 * The player may close it, by its button or its title bar: the window goes, the job decides what that means
 * (ClosedByPlayer). While the game has a window it takes no focus, and it stays above a game that fills the screen.
 *
 * All members may be called from any thread, the destructor excepted.
 */
class ProgressWindow {
    public:
    struct Description {
        /// Empty: the game's name.
        std::string title;
        std::string heading;
        /// May have several lines. The window grows with it, up to half the screen.
        std::string message;
        /// Under the bar.
        std::string line;
        /// Of the cancel button; empty: "Cancel", in French on a French system.
        std::string cancelLabel;
        /// The steps of the job; 0 when they are not known yet: a part of the bar moves to and fro.
        uint32_t total = 0;
        bool cancelButton = false;
        /// The bar never has a total, whatever Update says.
        bool noTotal = false;
        /// The bar stays empty while there is no total.
        bool still = false;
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
    /// True once the player closed the window; the end of the job does not count.
    bool ClosedByPlayer() const;

    /**
     * What the window shows from its next picture on.
     *
     * @param total  0: not known
     * @param message, line  null to leave the text as it is
     */
    void Update(uint32_t done, uint32_t total, const char* message, const char* line);

    /**
     * Closes the window and returns once it is gone. Again: nothing.
     */
    void Close();

    private:
    class Window;

    std::unique_ptr<Window> m_window;
};
