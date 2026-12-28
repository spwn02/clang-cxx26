// RUN: %check_clang_tidy -std=c++20-or-later %s bugprone-unchecked-optional-access %t -- -- -I %S/Inputs/unchecked-optional-access

// An object of a class that `co_await` returns: an assertion failed.

#include "absl/types/optional.h"

namespace std {
template <class R, class...> struct coroutine_traits {
  using promise_type = typename R::promise_type;
};
template <class P = void> struct coroutine_handle {
  static coroutine_handle from_address(void *) noexcept;
  operator coroutine_handle<>() const noexcept;
};
template <> struct coroutine_handle<void> {
  static coroutine_handle from_address(void *) noexcept;
};
struct suspend_always {
  bool await_ready() noexcept;
  void await_suspend(coroutine_handle<>) noexcept;
  void await_resume() noexcept;
};
} // namespace std

struct Task {
  struct promise_type {
    Task get_return_object();
    std::suspend_always initial_suspend() noexcept;
    std::suspend_always final_suspend() noexcept;
    void return_void();
    void unhandled_exception();
  };
};
template <class T> struct Awaitable {
  bool await_ready();
  void await_suspend(std::coroutine_handle<>);
  T await_resume();
};
struct Aggregate {
  absl::optional<int> o;
  int n;
};
void sink(int);

Task unchecked() {
  absl::optional<int> o = co_await Awaitable<absl::optional<int>>{};
  sink(*o);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: unchecked access to optional value
}

Task checked() {
  if (absl::optional<int> o = co_await Awaitable<absl::optional<int>>{})
    sink(*o);
}

Task member() {
  auto a = co_await Awaitable<Aggregate>{};
  if (a.o)
    sink(*a.o);
  sink(*a.o);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: unchecked access to optional value
}
