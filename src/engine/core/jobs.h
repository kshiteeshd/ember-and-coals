#pragma once
// The job pool: one set of worker threads (every core but one, which the main thread keeps) that
// any heavy CPU work splits across. parallelFor(n, f) runs f(0..n-1) over the pool and the
// calling thread together and returns when all are done. Safe to call from any thread; calls from
// several threads at once simply share the workers. Nested calls run inline (no deadlock).
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace ew::jobs {

class Pool {
public:
  static Pool& get() { static Pool p; return p; }
  int workers() const { return (int)threads.size(); }

  template <class F> void parallelFor(int n, F&& f) {
    if (n <= 0) return;
    if (n == 1 || threads.empty() || inWorker()) { for (int i = 0; i < n; i++) f(i); return; }
    struct Batch { std::atomic<int> next{ 0 }, done{ 0 }; int n; std::function<void(int)> fn; std::mutex m; std::condition_variable cv; };
    auto b = std::make_shared<Batch>();
    b->n = n; b->fn = f;
    auto work = [b]() {
      int i, did = 0;
      while ((i = b->next.fetch_add(1)) < b->n) { b->fn(i); did++; }
      if (did && b->done.fetch_add(did) + did == b->n) { std::lock_guard<std::mutex> l(b->m); b->cv.notify_all(); }
    };
    {
      std::lock_guard<std::mutex> l(m);
      for (int k = 0; k < std::min(n - 1, workers()); k++) q.push_back(work);
    }
    cv.notify_all();
    work();   // the caller helps
    std::unique_lock<std::mutex> l(b->m);
    b->cv.wait(l, [&] { return b->done.load() == b->n; });
  }

  ~Pool() {
    { std::lock_guard<std::mutex> l(m); stop = true; }
    cv.notify_all();
    for (auto& t : threads) t.join();
  }

private:
  Pool() {
    int n = std::clamp((int)std::thread::hardware_concurrency() - 1, 1, 31);
    for (int i = 0; i < n; i++)
      threads.emplace_back([this]() {
        inWorker() = true;
        for (;;) {
          std::function<void()> job;
          {
            std::unique_lock<std::mutex> l(m);
            cv.wait(l, [&] { return stop || !q.empty(); });
            if (stop && q.empty()) return;
            job = std::move(q.front()); q.pop_front();
          }
          job();
        }
      });
  }
  static bool& inWorker() { thread_local bool w = false; return w; }
  std::vector<std::thread> threads;
  std::deque<std::function<void()>> q;
  std::mutex m;
  std::condition_variable cv;
  bool stop = false;
};

/** f(i) for i in [0, n), spread over every free core. */
template <class F> void parallelFor(int n, F&& f) { Pool::get().parallelFor(n, std::forward<F>(f)); }
/** f(row) for every row in [y0, y1], in bands of rows. */
template <class F> void parallelRows(int y0, int y1, F&& f) {
  const int rows = y1 - y0 + 1, bands = std::min(rows, 64);
  parallelFor(bands, [&](int b) {
    for (int y = y0 + b * rows / bands, e = y0 + (b + 1) * rows / bands; y < e; y++) f(y);
  });
}

} // namespace ew::jobs
