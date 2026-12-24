#include "game/extensions/Common.h"
#include "engine/graphics/device/vulkan/ShaderSetup.h"
#include "game/ecs/Ecs.h"
#include <vector>

// The table "shaders": what the pack of translated programs holds, and the programs of an extension in it.

namespace ExtensionTables {
    static_assert(EXT_SHADERS_CODE_MAX == GxVk::SHADER_CODE_LIMIT);

    static RunningCalls s_running;

    static int ApiInfo(ext_shaders_info* info) {
        RunningCalls::Scope running(s_running);

        if (!info || info->struct_size < sizeof(ext_shaders_info) || !Serving()) {
            return 0;
        }

        try {
            const GxVk::ShadersHeld held = GxVk::DescribeShaders();
            info->flags = (held.ready ? EXT_SHADERS_READY : 0) | (held.made ? EXT_SHADERS_MADE : 0) | (held.again ? EXT_SHADERS_AGAIN : 0);
            info->programs = held.programs;
            info->modules = held.modules;
            info->refused = held.refused;
            info->added = held.added;
            info->bytes = held.bytes;
            return 1;
        } catch (const std::exception&) {
            return 0;
        }
    }

    static int ApiRebuild() {
        RunningCalls::Scope running(s_running);

        if (!Serving()) {
            return 0;
        }

        try {
            switch (GxVk::MakeShadersAgain()) {
                case GxVk::ShadersAgain::ThisStart:
                    return EXT_SHADERS_THIS_START;
                case GxVk::ShadersAgain::NextStart:
                    return EXT_SHADERS_NEXT_START;
                default:
                    return 0;
            }
        } catch (const std::exception&) {
            return 0;
        }
    }

    static int Add(const uint8_t* bytes, size_t size, ext_shaders_refused refused, void* user) {
        if (size > EXT_SHADERS_FILE_MAX) {
            return EXT_SHADERS_TOO_LARGE;
        }

        auto refuse = [&](uint32_t permutation, const char* why) {
            if (refused) {
                refused(user, permutation, why);
            }
        };

        switch (GxVk::AddShaders(bytes, size, refuse, [] { return !Serving(); })) {
            case GxVk::ShadersAdded::All:
                return EXT_SHADERS_ADDED;
            case GxVk::ShadersAdded::Some:
                return EXT_SHADERS_REFUSED;
            case GxVk::ShadersAdded::NotShaders:
                return EXT_SHADERS_NOT_SHADERS;
            default:
                return EXT_SHADERS_NOTHING;
        }
    }

    static int ApiAdd(const void* bytes, uint32_t size, ext_shaders_refused refused, void* user) {
        RunningCalls::Scope running(s_running);

        if (!bytes || !size || !Serving()) {
            return EXT_SHADERS_NOTHING;
        }

        try {
            return Add(static_cast<const uint8_t*>(bytes), size, refused, user);
        } catch (const std::exception&) {
            return EXT_SHADERS_NOTHING;
        }
    }

    static int ApiAddFile(const char* name, ext_shaders_refused refused, void* user) {
        RunningCalls::Scope running(s_running);

        if (!name || !*name || !Serving()) {
            return EXT_SHADERS_NOTHING;
        }

        try {
            std::vector<uint8_t> bytes;

            switch (ReadClientFile(name, EXT_SHADERS_FILE_MAX, bytes)) {
                case EXT_FILE_OK:
                    return Add(bytes.data(), bytes.size(), refused, user);
                case EXT_FILE_TOO_LARGE:
                    return EXT_SHADERS_TOO_LARGE;
                case EXT_FILE_NOT_READ:
                    return EXT_SHADERS_NOT_READ;
                default:
                    return EXT_SHADERS_NOT_FOUND;
            }
        } catch (const std::exception&) {
            return EXT_SHADERS_NOTHING;
        }
    }

    void ShadersForget() {
        StopServing();

        // A call may still be in `refused` of the DLL, or in a program: it stops at the next one.
        if (!s_running.End()) {
            Ecs::ExtensionHostKeepLoaded("the extension host is still inside a call of the table \"shaders\" on another thread: left loaded");
        }
    }

    const ext_shaders_api g_shaders = {
        sizeof(ext_shaders_api),
        EXT_SHADERS_VERSION,
        ApiInfo,
        ApiRebuild,
        ApiAdd,
        ApiAddFile,
    };
}
