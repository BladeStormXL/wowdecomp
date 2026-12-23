#include "engine/audio/Internal.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <stop_token>
#include <thread>
#include "engine/audio/Thread.h"
#include "miniaudio_config.h"

namespace audio::detail {

namespace {

// The library's view of the system's devices. One is made at the first use and kept: making one loads the system's
// sound interfaces, which is too much for a list that is read every second.
struct Context {
    ma_context context;
    bool ready = false;

    Context() { ready = ma_context_init(nullptr, 0, nullptr, &context) == MA_SUCCESS; }
    ~Context() {
        if (ready) {
            ma_context_uninit(&context);
        }
    }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
};

// Guards the context's list of devices, which the library hands out as one shared array, and the stand-in list.
std::mutex s_mutex;
std::shared_ptr<Context> s_context;
bool s_standIn = false;
std::vector<std::string> s_standInNames;
std::vector<uint32_t> s_standInChannels; // one a name

std::shared_ptr<Context> contextLocked() {
    if (!s_context) {
        auto context = std::make_shared<Context>();
        if (!context->ready) {
            return nullptr;
        }
        s_context = std::move(context);
    }
    return s_context;
}

// The queue between the mixing thread, which writes, and the device's thread, which takes.
class QueueDevice : public Device {
    public:
    uint32_t queued() const override {
        return m_write.load(std::memory_order_relaxed) - m_read.load(std::memory_order_acquire);
    }

    void write(const float* frames, uint32_t frameCount) override {
        const size_t channels = m_layout.count;
        const uint32_t write = m_write.load(std::memory_order_relaxed);
        const uint32_t space = Capacity - (write - m_read.load(std::memory_order_acquire));
        const uint32_t count = std::min(frameCount, space);
        const uint32_t offset = write & (Capacity - 1);
        const uint32_t first = std::min(count, Capacity - offset);
        std::copy_n(frames, first * channels, m_ring.begin() + static_cast<ptrdiff_t>(offset * channels));
        std::copy_n(frames + first * channels, (count - first) * channels, m_ring.begin());
        m_write.store(write + count, std::memory_order_release);
        m_fed.store(true, std::memory_order_relaxed);
    }

    Layout layout() const override { return m_layout; }
    bool changed() override { return m_changed.exchange(false, std::memory_order_acq_rel); }
    bool layoutChanged() override { return m_layoutChanged.exchange(false, std::memory_order_acq_rel); }
    uint64_t starved() const override { return m_starved.load(std::memory_order_relaxed); }

    protected:
    static constexpr uint32_t Capacity = 16384; // frames

    QueueDevice() = default;

    // Once, before the first frame is written or taken.
    void setLayout(const Layout& layout) {
        m_layout = layout;
        m_ring.assign(static_cast<size_t>(Capacity) * layout.count, 0.0f);
    }

    // The device's thread: copies what is ready and fills the rest with silence. No lock, no allocation. A null
    // output drops the frames.
    void take(float* out, uint32_t frameCount) {
        const uint32_t read = m_read.load(std::memory_order_relaxed);
        const uint32_t available = m_write.load(std::memory_order_acquire) - read;
        const uint32_t count = std::min<uint32_t>(frameCount, available);
        if (out) {
            const size_t channels = m_layout.count;
            const uint32_t offset = read & (Capacity - 1);
            const uint32_t first = std::min(count, Capacity - offset);
            std::memcpy(out, m_ring.data() + offset * channels, first * channels * sizeof(float));
            std::memcpy(out + first * channels, m_ring.data(), (count - first) * channels * sizeof(float));
            if (count < frameCount) {
                std::memset(out + count * channels, 0, (frameCount - count) * channels * sizeof(float));
            }
        }
        // Before the first frames come there is no sound to break.
        if (count < frameCount && m_fed.load(std::memory_order_relaxed)) {
            m_starved.fetch_add(frameCount - count, std::memory_order_relaxed);
        }
        m_read.store(read + count, std::memory_order_release);
    }

    std::atomic<bool> m_changed { false };
    std::atomic<bool> m_layoutChanged { false };

    private:
    Layout m_layout;
    std::vector<float> m_ring;
    std::atomic<uint32_t> m_write { 0 };
    std::atomic<uint32_t> m_read { 0 };
    std::atomic<uint64_t> m_starved { 0 };
    std::atomic<bool> m_fed { false };
};

class OpenDevice final : public QueueDevice {
    public:
    OpenDevice(Wake& wake, std::shared_ptr<Context> context) : m_wake(wake), m_context(std::move(context)) {}

    ~OpenDevice() override {
        if (m_deviceReady) {
            ma_device_uninit(&m_device);
        }
    }

    bool start(const std::string& name, uint32_t sampleRate, uint32_t periodFrames, uint32_t periods) {
        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        ma_device_id id;
        if (!name.empty()) {
            std::lock_guard lock(s_mutex);
            ma_device_info* infos = nullptr;
            ma_uint32 count = 0;
            if (ma_context_get_devices(&m_context->context, &infos, &count, nullptr, nullptr) == MA_SUCCESS) {
                for (ma_uint32 i = 0; i < count; i++) {
                    if (name == infos[i].name) {
                        id = infos[i].id;
                        config.playback.pDeviceID = &id;
                        break;
                    }
                }
            }
        }
        config.playback.format = ma_format_f32;
        // The device's own channels: the engine mixes for the speakers that are there.
        config.playback.channels = 0;
        config.sampleRate = sampleRate;
        config.periodSizeInFrames = periodFrames;
        config.periods = periods;
        config.dataCallback = &OpenDevice::onData;
        config.notificationCallback = &OpenDevice::onNotification;
        config.pUserData = this;
        if (ma_device_init(&m_context->context, &config, &m_device) != MA_SUCCESS) {
            return false;
        }
        Layout layout = layoutOf(m_device.playback.channels, m_device.playback.channelMap);
        if (layout.count == 0) {
            // More channels than the engine mixes for, or none it knows as a left and a right: two channels are
            // given and the library fits them to the device.
            ma_device_uninit(&m_device);
            config.playback.channels = 2;
            if (ma_device_init(&m_context->context, &config, &m_device) != MA_SUCCESS) {
                return false;
            }
            layout = Layout::standard(2);
        }
        setLayout(layout);
        m_nativeChannels = m_device.playback.internalChannels;
        std::copy_n(m_device.playback.internalChannelMap, MA_MAX_CHANNELS, m_nativeMap.begin());
        m_deviceReady = true;
        char buffer[MA_MAX_DEVICE_NAME_LENGTH + 1] = {};
        if (ma_device_get_name(&m_device, ma_device_type_playback, buffer, sizeof(buffer), nullptr) == MA_SUCCESS) {
            m_name = buffer;
        }
        return ma_device_start(&m_device) == MA_SUCCESS;
    }

    std::string name() const override { return m_name; }

    private:
    // The engine's name for each channel of a device; a count of 0 when the engine cannot mix for them.
    static Layout layoutOf(ma_uint32 channels, const ma_channel* map) {
        Layout layout;
        layout.count = 0;
        if (channels == 0 || channels > MaxChannels) {
            return layout;
        }
        layout.speakers.fill(Speaker::None);
        bool left = false;
        bool right = false;
        for (ma_uint32 i = 0; i < channels; i++) {
            Speaker speaker = Speaker::None;
            switch (map[i]) {
                case MA_CHANNEL_MONO: speaker = Speaker::Mono; break;
                case MA_CHANNEL_FRONT_LEFT: speaker = Speaker::FrontLeft; left = true; break;
                case MA_CHANNEL_FRONT_RIGHT: speaker = Speaker::FrontRight; right = true; break;
                case MA_CHANNEL_FRONT_CENTER: speaker = Speaker::FrontCenter; break;
                case MA_CHANNEL_LFE: speaker = Speaker::LowFrequency; break;
                case MA_CHANNEL_BACK_LEFT: speaker = Speaker::BackLeft; break;
                case MA_CHANNEL_BACK_RIGHT: speaker = Speaker::BackRight; break;
                case MA_CHANNEL_BACK_CENTER: speaker = Speaker::BackCenter; break;
                case MA_CHANNEL_SIDE_LEFT: speaker = Speaker::SideLeft; break;
                case MA_CHANNEL_SIDE_RIGHT: speaker = Speaker::SideRight; break;
                default: break;
            }
            layout.speakers[i] = speaker;
        }
        if (channels == 1) {
            layout.speakers[0] = Speaker::Mono;
        } else if (channels > 2 && !(left && right)) {
            return layout;
        }
        layout.count = channels;
        return layout;
    }

    static void onData(ma_device* device, void* output, const void*, ma_uint32 frameCount) {
        auto* self = static_cast<OpenDevice*>(device->pUserData);
        self->take(static_cast<float*>(output), frameCount);
        self->m_wake.signal();
    }

    static void onNotification(const ma_device_notification* notification) {
        auto* self = static_cast<OpenDevice*>(notification->pDevice->pUserData);
        if (notification->type == ma_device_notification_type_stopped || notification->type == ma_device_notification_type_rerouted) {
            self->m_changed.store(true, std::memory_order_release);
        }
        if (notification->type == ma_device_notification_type_rerouted) {
            // The output it now plays on may have other speakers than the ones the engine mixes for.
            const ma_device* device = notification->pDevice;
            if (device->playback.internalChannels != self->m_nativeChannels || !std::equal(self->m_nativeMap.begin(), self->m_nativeMap.begin() + std::min<ma_uint32>(self->m_nativeChannels, MA_MAX_CHANNELS), device->playback.internalChannelMap)) {
                self->m_layoutChanged.store(true, std::memory_order_release);
            }
        }
    }

    Wake& m_wake;
    std::shared_ptr<Context> m_context; // outlives the device
    ma_device m_device;
    bool m_deviceReady = false;
    std::string m_name;
    ma_uint32 m_nativeChannels = 0;
    std::array<ma_channel, MA_MAX_CHANNELS> m_nativeMap {};
};

// A device of the stand-in list: a thread takes a period of frames at the pace of the clock, as a device's thread
// does, and drops them. When its name leaves the list it stops taking, like a device that was unplugged.
class StandInDevice final : public QueueDevice {
    public:
    StandInDevice(Wake& wake, std::string name, uint32_t channels, uint32_t sampleRate, uint32_t periodFrames) : m_wake(wake), m_name(std::move(name)), m_channels(channels), m_sampleRate(sampleRate), m_periodFrames(periodFrames) {
        setLayout(Layout::standard(channels));
        m_thread = std::jthread([this](std::stop_token stop) { run(stop); });
    }

    std::string name() const override { return m_name; }

    private:
    void run(std::stop_token stop) {
        raiseToDevicePriority();
        const auto period = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(static_cast<double>(m_periodFrames) / static_cast<double>(m_sampleRate)));
        auto next = std::chrono::steady_clock::now() + period;
        bool present = true;
        while (!stop.stop_requested()) {
            std::this_thread::sleep_until(next);
            next += period;
            if (present) {
                std::lock_guard lock(s_mutex);
                const auto found = std::find(s_standInNames.begin(), s_standInNames.end(), m_name);
                present = s_standIn && found != s_standInNames.end();
                if (!present) {
                    m_changed.store(true, std::memory_order_release);
                } else if (const uint32_t channels = s_standInChannels[static_cast<size_t>(found - s_standInNames.begin())]; channels != m_channels && channels != 0) {
                    // Its speakers were set up otherwise; it goes on taking the frames it was opened for.
                    m_channels = channels;
                    m_layoutChanged.store(true, std::memory_order_release);
                }
            }
            if (present) {
                take(nullptr, m_periodFrames);
                m_wake.signal();
            }
        }
    }

    Wake& m_wake;
    std::string m_name;
    uint32_t m_channels; // as the list last gave them; the device's thread only
    uint32_t m_sampleRate;
    uint32_t m_periodFrames;
    std::jthread m_thread;
};

}

std::unique_ptr<Device> Device::open(const std::string& name, uint32_t sampleRate, uint32_t periodFrames, uint32_t periods, Wake& wake) {
    std::shared_ptr<Context> context;
    {
        std::lock_guard lock(s_mutex);
        if (s_standIn) {
            if (s_standInNames.empty()) {
                return nullptr;
            }
            // As with the system's devices: a name that is not in the list gives the default one.
            const auto found = std::find(s_standInNames.begin(), s_standInNames.end(), name);
            const size_t index = found != s_standInNames.end() ? static_cast<size_t>(found - s_standInNames.begin()) : 0;
            if (s_standInChannels[index] == 0) {
                return nullptr;
            }
            return std::make_unique<StandInDevice>(wake, s_standInNames[index], s_standInChannels[index], sampleRate, periodFrames);
        }
        context = contextLocked();
    }
    if (!context) {
        return nullptr;
    }
    auto device = std::make_unique<OpenDevice>(wake, std::move(context));
    if (!device->start(name, sampleRate, periodFrames, periods)) {
        return nullptr;
    }
    return device;
}

std::vector<std::string> Device::list() {
    std::lock_guard lock(s_mutex);
    if (s_standIn) {
        return s_standInNames;
    }
    std::vector<std::string> names;
    const std::shared_ptr<Context> context = contextLocked();
    if (!context) {
        return names;
    }
    ma_device_info* infos = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&context->context, &infos, &count, nullptr, nullptr) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < count; i++) {
            // The system's default device comes first, whatever its place in the system's list.
            if (infos[i].isDefault) {
                names.emplace(names.begin(), infos[i].name);
            } else {
                names.emplace_back(infos[i].name);
            }
        }
    }
    return names;
}

void Device::standIn(bool enabled, std::vector<std::string> names) {
    std::lock_guard lock(s_mutex);
    s_standIn = enabled;
    s_standInNames.clear();
    s_standInChannels.clear();
    for (std::string& name : names) {
        // "Name|6" is a device of six channels.
        uint32_t channels = 2;
        if (const size_t bar = name.rfind('|'); bar != std::string::npos) {
            channels = std::clamp(static_cast<uint32_t>(std::atoi(name.c_str() + bar + 1)), 0u, MaxChannels);
            name.resize(bar);
        }
        s_standInNames.push_back(std::move(name));
        s_standInChannels.push_back(channels);
    }
}

}
