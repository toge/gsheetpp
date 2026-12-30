#pragma once

/**
 * @file async_executor.hpp
 * @brief 非同期処理を有界スレッドプールで実行するための内部エグゼキュータです。
 */

#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace gsheetpp::detail {

/**
 * @brief 固定数のワーカースレッドで非同期タスクを処理します。
 */
class AsyncExecutor {
public:
  /**
   * @brief プロセス全体で共有するエグゼキュータを返します。
   * @return シングルトンエグゼキュータです。
   */
  static auto instance() -> AsyncExecutor&;

  AsyncExecutor(AsyncExecutor const&)                    = delete;
  auto operator=(AsyncExecutor const&) -> AsyncExecutor& = delete;
  AsyncExecutor(AsyncExecutor&&)                         = delete;
  auto operator=(AsyncExecutor&&) -> AsyncExecutor&      = delete;

  /**
   * @brief タスクをキューへ投入し、実行結果を待つ future を返します。
   *
   * ワーカースレッドから再入した場合は、プール枯渇によるデッドロックを避けるため
   * その場でインライン実行します。
   * @tparam Fn 実行する callable の型です。
   * @param fn 実行する callable です。
   * @return タスクの結果を返す future です。
   */
  template <class Fn>
  auto submit(Fn&& fn) -> std::future<std::invoke_result_t<Fn>> {
    using Result = std::invoke_result_t<Fn>;
    auto task    = std::make_shared<std::packaged_task<Result()>>(std::forward<Fn>(fn));
    auto future  = task->get_future();
    if (is_worker_thread()) {
      (*task)();
      return future;
    }
    enqueue([task = std::move(task)] { (*task)(); });
    return future;
  }

private:
  explicit AsyncExecutor(unsigned worker_count);
  ~AsyncExecutor();

  static auto is_worker_thread() -> bool;
  auto enqueue(std::function<void()> task) -> void;
  auto worker_loop() -> void;

  std::mutex                         mutex_{};
  std::condition_variable            cv_{};
  std::queue<std::function<void()>>  tasks_{};
  std::vector<std::thread>           workers_{};
  bool                               stopping_{false};
};

}  // namespace gsheetpp::detail
