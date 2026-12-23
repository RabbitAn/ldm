#pragma once

#include <QElapsedTimer>
#include <QMutex>
#include <atomic>

// 全局令牌桶限速器（线程安全）
class RateLimiter
{
public:
    RateLimiter() = default;

    // 设置速率（字节/秒），0 表示不限速
    void setRate(qint64 bytesPerSecond);
    qint64 rate() const { return m_rate.load(); }

    // 消耗 bytes 个令牌；若超出速率则阻塞等待（每步最多 100ms 以便检查中止）
    // abortFlag 非空时若被置位则提前返回
    void acquire(qint64 bytes, const std::atomic<bool>* abortFlag = nullptr);

    // 任务重启时调用，重置桶
    void reset();

private:
    std::atomic<qint64> m_rate{0};
    QMutex m_mutex;
    double m_tokens = 0;
    QElapsedTimer m_timer;
    bool m_started = false;
};
