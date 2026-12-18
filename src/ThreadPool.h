// ThreadPool.h - tiny persistent thread pool with a blocking parallelFor.
// Workers stay alive between calls, so a parallelFor costs only a wake-up, not a thread spawn.
#pragma once
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

class ThreadPool {
public:
    explicit ThreadPool(int n) {
        for (int i = 0; i < n; ++i)
            m_workers.emplace_back([this, i] { workerLoop(i); });
    }
    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_quit = true;
            ++m_generation;
        }
        m_cv.notify_all();
        for (auto& t : m_workers) t.join();
    }
    int size() const { return int(m_workers.size()); }

    // Split [0, count) into one contiguous chunk per worker and run fn(begin, end) on each.
    void parallelFor(int count, const std::function<void(int, int)>& fn) {
        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_job = &fn;
            m_count = count;
            m_pending = size();
            ++m_generation;
        }
        m_cv.notify_all();
        std::unique_lock<std::mutex> lk(m_mx);
        m_done.wait(lk, [this] { return m_pending == 0; });
        m_job = nullptr;
    }

private:
    void workerLoop(int id) {
        unsigned long seen = 0;
        for (;;) {
            const std::function<void(int, int)>* job;
            int count;
            {
                std::unique_lock<std::mutex> lk(m_mx);
                m_cv.wait(lk, [&] { return m_generation != seen; });
                seen = m_generation;
                if (m_quit) return;
                job = m_job;
                count = m_count;
            }
            int n = size();
            int begin = int((long long)count * id / n);
            int end = int((long long)count * (id + 1) / n);
            if (begin < end) (*job)(begin, end);
            {
                std::lock_guard<std::mutex> lk(m_mx);
                if (--m_pending == 0) m_done.notify_one();
            }
        }
    }

    std::vector<std::thread> m_workers;
    std::mutex m_mx;
    std::condition_variable m_cv, m_done;
    const std::function<void(int, int)>* m_job = nullptr;
    int m_count = 0, m_pending = 0;
    unsigned long m_generation = 0;
    bool m_quit = false;
};
