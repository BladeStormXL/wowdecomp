#pragma once

#include <cstdint>
#include <string>

namespace GxVk {

/**
 * A file that is there while a program is translated. When the translator ends the client, or never comes back and the player ends it,
 * the next start finds the file and leaves that program alone. A client that is ended by force in these milliseconds leaves it too:
 * nothing tells the two apart.
 */
class TranslationMarker {
    public:
    /// Takes the file, or makes it. While another client has it, or where no file can be made, this one goes on without.
    /// @param version  of the translator: what an older one left says nothing of it
    TranslationMarker(const std::string& file, uint32_t version);
    /// Takes the file away, unless a former client left it.
    ~TranslationMarker();
    TranslationMarker(const TranslationMarker&) = delete;
    TranslationMarker& operator=(const TranslationMarker&) = delete;

    /// A former client began this and did not end it.
    bool WasLeft() const { return this->m_left; }

    private:
    std::string m_fileName;
    /// A Windows handle, null when there is no file.
    void* m_file = nullptr;
    bool m_left = false;
};

} // namespace GxVk
