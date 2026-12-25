#include "engine/graphics/device/vulkan/Releases.h"
#include <utility>

namespace GxVk {

Releases::Releases(Context& context) : m_context(context), m_thread([this] { this->Run(); }) {
}

Releases::~Releases() {
    {
        const std::lock_guard lock(this->m_mutex);
        this->m_stop = true;
    }

    this->m_added.notify_one();
    this->m_thread.join();
}

void Releases::Add(const Buffer& buffer) {
    if (buffer.handle) {
        this->Add([this, held = buffer]() mutable { this->m_context.DestroyBuffer(held); });
    }
}

void Releases::Add(const Image& image) {
    if (image.handle) {
        this->Add([this, held = image]() mutable { this->m_context.DestroyImage(held); });
    }
}

void Releases::Add(VkBufferView view) {
    if (view) {
        this->Add([this, view] { vkDestroyBufferView(this->m_context.m_device, view, nullptr); });
    }
}

void Releases::Add(VkImageView view) {
    if (view) {
        this->Add([this, view] { vkDestroyImageView(this->m_context.m_device, view, nullptr); });
    }
}

void Releases::Add(VkPipeline pipeline) {
    if (pipeline) {
        this->Add([this, pipeline] { vkDestroyPipeline(this->m_context.m_device, pipeline, nullptr); });
    }
}

void Releases::Add(std::function<void()> work) {
    {
        const std::lock_guard lock(this->m_mutex);
        this->m_work.push_back(std::move(work));
    }

    this->m_added.notify_one();
}

bool Releases::Finish() {
    std::unique_lock lock(this->m_mutex);
    const auto idle = [this] { return this->m_work.empty() && !this->m_busy; };
    const bool worked = !idle();
    this->m_finished.wait(lock, idle);
    return worked;
}

void Releases::Run() {
    std::vector<std::function<void()>> work;
    std::unique_lock lock(this->m_mutex);

    while (true) {
        this->m_added.wait(lock, [this] { return this->m_stop || !this->m_work.empty(); });

        if (this->m_work.empty()) {
            return;
        }

        work.swap(this->m_work);
        this->m_busy = true;
        lock.unlock();

        for (const std::function<void()>& one : work) {
            one();
        }

        work.clear();
        lock.lock();
        this->m_busy = false;
        this->m_finished.notify_all();
    }
}

} // namespace GxVk
