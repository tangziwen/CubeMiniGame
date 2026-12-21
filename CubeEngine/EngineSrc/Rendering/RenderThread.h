#pragma once

#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

namespace tzw
{
// One frame at a time. The producer can reuse scene state once the list is
// sealed. Device resources remain borrowed through playback and the GPU fence.
class RenderThread
{
public:
    ~RenderThread();
    void submit(std::function<void()> build, std::function<void()> execute);
    void flush();
    void shutdown();

private:
    enum class Phase { Idle, Build, Execute, Stop };
    void run();

    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_changed;
    Phase m_phase = Phase::Idle;
    std::function<void()> m_build;
    std::function<void()> m_execute;
    std::exception_ptr m_failure;
};
}
