#include "ratelimiter.h"

#include <QThread>
#include <QtGlobal>

void RateLimiter::setRate(qint64 bytesPerSecond)
{
    QMutexLocker lock(&m_mutex);
    m_rate.store(qMax<qint64>(0, bytesPerSecond));
    m_tokens = 0;
    m_timer.restart();
    m_started = true;
}

void RateLimiter::reset()
{
    QMutexLocker lock(&m_mutex);
    m_tokens = 0;
    m_timer.restart();
    m_started = true;
}

void RateLimiter::acquire(qint64 bytes, const std::atomic<bool>* abortFlag)
{
    const qint64 r = m_rate.load();
    if (r <= 0 || bytes <= 0)
        return;

    QMutexLocker lock(&m_mutex);
    if (!m_started) {
        m_timer.start();
        m_started = true;
    }
    // 上限：最多积攒 1 秒的令牌，避免长时间空闲后突发
    const double burst = static_cast<double>(r);
    m_tokens = qMin(m_tokens + m_timer.restart() * static_cast<double>(r) / 1000.0, burst);
    m_tokens -= static_cast<double>(bytes);

    while (m_tokens < 0) {
        if (abortFlag && abortFlag->load())
            return;
        const double needMs = (-m_tokens) * 1000.0 / static_cast<double>(r);
        const int waitMs = static_cast<int>(qBound(5.0, needMs, 100.0));
        m_mutex.unlock();
        QThread::msleep(static_cast<unsigned long>(waitMs));
        m_mutex.lock();
        if (m_rate.load() <= 0)
            return;
        const double newRate = static_cast<double>(m_rate.load());
        m_tokens += m_timer.restart() * newRate / 1000.0;
    }
}
