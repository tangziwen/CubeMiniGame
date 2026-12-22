#pragma once

#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

namespace tzw
{
// One submitted frame may overlap the next logic tick. flush() returns
// ownership of the view state and device resources to the producer.
class RenderThread
{
public:
    ~RenderThread();
    static bool isInRenderThread();
    void submit(std::function<void()> build, std::function<void()> execute, bool threaded = true);
    void flush();
    void shutdown();

private:
    enum class Phase { Idle, Pending, Stop };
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

#define IS_IN_RENDER_THREAD() (::tzw::RenderThread::isInRenderThread())
