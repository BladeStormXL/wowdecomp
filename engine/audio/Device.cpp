#include "engine/audio/Internal.h"

#include <algorithm>
#include <chrono>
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

    void write(const float* stereoFrames, uint32_t frameCount) override {
        const uint32_t write = m_write.load(std::memory_order_relaxed);
        const uint32_t space = Capacity - (write - m_read.load(std::memory_order_acquire));
        const uint32_t count = std::min(frameCount, space);
        const uint32_t offset = write & (Capacity - 1);
        const uint32_t first = std::min(count, Capacity - offset);
        std::copy_n(stereoFrames, static_cast<size_t>(first) * 2, m_ring.begin() + static_cast<ptrdiff_t>(offset * 2));
        std::copy_n(stereoFrames + static_cast<size_t>(first) * 2, static_cast<size_t>(count - first) * 2, m_ring.begin());
        m_write.store(write + count, std::memory_order_release);
        m_fed.store(true, std::memory_order_relaxed);
    }

    bool changed() override { return m_changed.exchange(false, std::memory_order_acq_rel); }
    uint64_t starved() const override { return m_starved.load(std::memory_order_relaxed); }

    protected:
    static constexpr uint32_t Capacity = 16384; // frames

    QueueDevice() : m_ring(Capacity * 2, 0.0f) {}

    // The device's thread: copies what is ready and fills the rest with silence. No lock, no allocation. A null
    // output drops the frames.
    void take(float* out, uint32_t frameCount) {
        const uint32_t read = m_read.load(std::memory_order_relaxed);
        const uint32_t available = m_write.load(std::memory_order_acquire) - read;
        const uint32_t count = std::min<uint32_t>(frameCount, available);
        if (out) {
            const uint32_t offset = read & (Capacity - 1);
            const uint32_t first = std::min(count, Capacity - offset);
            std::memcpy(out, m_ring.data() + static_cast<size_t>(offset) * 2, static_cast<size_t>(first) * 2 * sizeof(float));
            std::memcpy(out + static_cast<size_t>(first) * 2, m_ring.data(), static_cast<size_t>(count - first) * 2 * sizeof(float));
            if (count < frameCount) {
                std::memset(out + static_cast<size_t>(count) * 2, 0, static_cast<size_t>(frameCount - count) * 2 * sizeof(float));
            }
        }
        // Before the first frames come there is no sound to break.
        if (count < frameCount && m_fed.load(std::memory_order_relaxed)) {
            m_starved.fetch_add(frameCount - count, std::memory_order_relaxed);
        }
        m_read.store(read + count, std::memory_order_release);
    }

    std::atomic<bool> m_changed { false };

    private:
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
        config.playback.channels = 2;
        config.sampleRate = sampleRate;
        config.periodSizeInFrames = periodFrames;
        config.periods = periods;
        config.dataCallback = &OpenDevice::onData;
        config.notificationCallback = &OpenDevice::onNotification;
        config.pUserData = this;
        if (ma_device_init(&m_context->context, &config, &m_device) != MA_SUCCESS) {
            return false;
        }
        m_deviceReady = true;
        char buffer[MA_MAX_DEVICE_NAME_LENGTH + 1] = {};
        if (ma_device_get_name(&m_device, ma_device_type_playback, buffer, sizeof(buffer), nullptr) == MA_SUCCESS) {
            m_name = buffer;
        }
        return ma_device_start(&m_device) == MA_SUCCESS;
    }

    std::string name() const override { return m_name; }

    private:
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
    }

    Wake& m_wake;
    std::shared_ptr<Context> m_context; // outlives the device
    ma_device m_device;
    bool m_deviceReady = false;
    std::string m_name;
};

// A device of the stand-in list: a thread takes a period of frames at the pace of the clock, as a device's thread
// does, and drops them. When its name leaves the list it stops taking, like a device that was unplugged.
class StandInDevice final : public QueueDevice {
    public:
    StandInDevice(Wake& wake, std::string name, uint32_t sampleRate, uint32_t periodFrames) : m_wake(wake), m_name(std::move(name)), m_sampleRate(sampleRate), m_periodFrames(periodFrames) {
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
                present = s_standIn && std::find(s_standInNames.begin(), s_standInNames.end(), m_name) != s_standInNames.end();
                if (!present) {
                    m_changed.store(true, std::memory_order_release);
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
            const bool known = std::find(s_standInNames.begin(), s_standInNames.end(), name) != s_standInNames.end();
            return std::make_unique<StandInDevice>(wake, known ? name : s_standInNames.front(), sampleRate, periodFrames);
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
    s_standInNames = std::move(names);
}

}
