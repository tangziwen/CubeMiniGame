#include "RenderThread.h"
#include <utility>

namespace tzw
{
namespace
{
    thread_local RenderThread* g_CurrentRenderThread = nullptr;

    struct RenderThreadScope
    {
        RenderThread* previous = g_CurrentRenderThread;

        explicit RenderThreadScope(RenderThread* thread) { g_CurrentRenderThread = thread; }
        ~RenderThreadScope() { g_CurrentRenderThread = previous; }
    };
}

bool RenderThread::isInRenderThread()
{
    return g_CurrentRenderThread != nullptr;
}

RenderThread::~RenderThread()
{
    shutdown();
}

void RenderThread::submit(std::function<void()> build, std::function<void()> execute, bool threaded)
{
    flush();
    if (!threaded)
    {
        RenderThreadScope scope(this);
        build();
        execute();
        return;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_thread.joinable())
        m_thread = std::thread(&RenderThread::run, this);
    m_build = std::move(build);
    m_execute = std::move(execute);
    m_phase = Phase::Pending;
    m_changed.notify_all();
}

void RenderThread::flush()
{
    if (g_CurrentRenderThread == this) return;
    std::unique_lock<std::mutex> lock(m_mutex);
    m_changed.wait(lock, [this] { return m_phase == Phase::Idle || m_phase == Phase::Stop; });
    if (m_failure) std::rethrow_exception(m_failure);
}

void RenderThread::shutdown()
{
    std::unique_lock<std::mutex> lock(m_mutex);
    if (!m_thread.joinable()) return;
    m_changed.wait(lock, [this] { return m_phase == Phase::Idle; });
    m_phase = Phase::Stop;
    m_changed.notify_all();
    lock.unlock();
    m_thread.join();
}

void RenderThread::run()
{
    RenderThreadScope scope(this);
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;)
    {
        m_changed.wait(lock, [this] { return m_phase != Phase::Idle; });
        if (m_phase == Phase::Stop) return;
        lock.unlock();
        try
        {
            m_build();
            m_execute();
            lock.lock();
        }
        catch (...)
        {
            lock.lock();
            m_failure = std::current_exception();
        }
        m_build = {};
        m_execute = {};
        m_phase = Phase::Idle;
        m_changed.notify_all();
    }
}
}
