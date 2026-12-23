#include "engine/audio/Internal.h"

#include <algorithm>
#include <cstring>
#include "miniaudio_config.h"

namespace audio::detail {

namespace {

class OpenDevice final : public Device {
    public:
    explicit OpenDevice(Wake& wake) : m_wake(wake), m_ring(Capacity * 2, 0.0f) {}

    ~OpenDevice() override {
        if (m_deviceReady) {
            ma_device_uninit(&m_device);
        }
        if (m_contextReady) {
            ma_context_uninit(&m_context);
        }
    }

    bool start(const std::string& name, uint32_t sampleRate, uint32_t periodFrames, uint32_t periods) {
        if (ma_context_init(nullptr, 0, nullptr, &m_context) != MA_SUCCESS) {
            return false;
        }
        m_contextReady = true;
        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        ma_device_id id;
        if (!name.empty()) {
            ma_device_info* infos = nullptr;
            ma_uint32 count = 0;
            if (ma_context_get_devices(&m_context, &infos, &count, nullptr, nullptr) == MA_SUCCESS) {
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
        if (ma_device_init(&m_context, &config, &m_device) != MA_SUCCESS) {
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
    }

    bool changed() override { return m_changed.exchange(false, std::memory_order_acq_rel); }
    uint64_t starved() const override { return m_starved.load(std::memory_order_relaxed); }

    private:
    static constexpr uint32_t Capacity = 16384; // frames

    // The device's thread: copies what is ready, no lock, no allocation.
    static void onData(ma_device* device, void* output, const void*, ma_uint32 frameCount) {
        auto* self = static_cast<OpenDevice*>(device->pUserData);
        auto* out = static_cast<float*>(output);
        const uint32_t read = self->m_read.load(std::memory_order_relaxed);
        const uint32_t available = self->m_write.load(std::memory_order_acquire) - read;
        const uint32_t count = std::min<uint32_t>(frameCount, available);
        const uint32_t offset = read & (Capacity - 1);
        const uint32_t first = std::min(count, Capacity - offset);
        std::memcpy(out, self->m_ring.data() + static_cast<size_t>(offset) * 2, static_cast<size_t>(first) * 2 * sizeof(float));
        std::memcpy(out + static_cast<size_t>(first) * 2, self->m_ring.data(), static_cast<size_t>(count - first) * 2 * sizeof(float));
        if (count < frameCount) {
            std::memset(out + static_cast<size_t>(count) * 2, 0, static_cast<size_t>(frameCount - count) * 2 * sizeof(float));
            self->m_starved.fetch_add(frameCount - count, std::memory_order_relaxed);
        }
        self->m_read.store(read + count, std::memory_order_release);
        self->m_wake.signal();
    }

    static void onNotification(const ma_device_notification* notification) {
        auto* self = static_cast<OpenDevice*>(notification->pDevice->pUserData);
        if (notification->type == ma_device_notification_type_stopped || notification->type == ma_device_notification_type_rerouted) {
            self->m_changed.store(true, std::memory_order_release);
        }
    }

    Wake& m_wake;
    ma_context m_context;
    ma_device m_device;
    bool m_contextReady = false;
    bool m_deviceReady = false;
    std::string m_name;
    std::vector<float> m_ring;
    std::atomic<uint32_t> m_write { 0 };
    std::atomic<uint32_t> m_read { 0 };
    std::atomic<bool> m_changed { false };
    std::atomic<uint64_t> m_starved { 0 };
};

}

std::unique_ptr<Device> Device::open(const std::string& name, uint32_t sampleRate, uint32_t periodFrames, uint32_t periods, Wake& wake) {
    auto device = std::make_unique<OpenDevice>(wake);
    if (!device->start(name, sampleRate, periodFrames, periods)) {
        return nullptr;
    }
    return device;
}

std::vector<std::string> Device::list() {
    std::vector<std::string> names;
    ma_context context;
    if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) {
        return names;
    }
    ma_device_info* infos = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&context, &infos, &count, nullptr, nullptr) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < count; i++) {
            names.emplace_back(infos[i].name);
        }
    }
    ma_context_uninit(&context);
    return names;
}

}
