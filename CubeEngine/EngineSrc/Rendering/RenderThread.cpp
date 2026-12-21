#include "RenderThread.h"
#include <utility>

namespace tzw
{
namespace
{
    thread_local RenderThread* g_CurrentRenderThread = nullptr;
}

RenderThread::~RenderThread()
{
    shutdown();
}

void RenderThread::submit(std::function<void()> build, std::function<void()> execute)
{
    flush();
    std::unique_lock<std::mutex> lock(m_mutex);
    if (!m_thread.joinable())
    {
        m_thread = std::thread(&RenderThread::run, this);
    }
    m_build = std::move(build);
    m_execute = std::move(execute);
    m_phase = Phase::Build;
    m_changed.notify_all();
    m_changed.wait(lock, [this] { return m_phase != Phase::Build; });
    if (m_failure) std::rethrow_exception(m_failure);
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
    g_CurrentRenderThread = this;
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;)
    {
        m_changed.wait(lock, [this] { return m_phase == Phase::Build || m_phase == Phase::Stop; });
        if (m_phase == Phase::Stop) return;
        lock.unlock();
        try
        {
            m_build();
            lock.lock();
            m_phase = Phase::Execute;
            m_changed.notify_all();
            lock.unlock();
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
