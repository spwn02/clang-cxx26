// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t | FileCheck %s

// A suspension point in the body of an expansion statement ('template for'):
// the body has a declaration context of its own, which is not a function, and
// the check of where a suspension point may appear took it for a context
// outside a function ("'co_await' cannot be used outside a function"). What is
// suspended is the function around the expansion statement, and the promise,
// the parameter moves and the initial and final suspend points belong to it,
// also when the first suspension point is in an expansion statement.

#include <coroutine>
#include <initializer_list>

extern "C" int printf(const char *, ...);

static int Suspensions = 0;

// An awaiter that suspends, so that the coroutine has to be resumed.
struct Suspend {
  bool await_ready() const noexcept { return false; }
  void await_suspend(std::coroutine_handle<>) noexcept { ++Suspensions; }
  void await_resume() const noexcept {}
};

struct Task {
  struct promise_type {
    int Result = 0;
    Task get_return_object() {
      return Task{std::coroutine_handle<promise_type>::from_promise(*this)};
    }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_value(int V) { Result = V; }
    void unhandled_exception() {}
    std::suspend_always yield_value(int V) {
      Result = V;
      return {};
    }
  };
  std::coroutine_handle<promise_type> H;
  // Runs the coroutine to its end and returns what it returned.
  int run() {
    int Steps = 0;
    while (!H.done()) {
      H.resume();
      ++Steps;
    }
    int R = H.promise().Result;
    H.destroy();
    return R * 100 + Steps;
  }
};

Task await_in_expansion() {
  int Sum = 0;
  template for (auto V : {1, 2, 3}) {
    co_await Suspend{};
    Sum += V;
  }
  co_return Sum;
}

Task return_in_expansion(int Limit) {
  int Sum = 0;
  template for (auto V : {1, 2, 3, 4}) {
    co_await Suspend{};
    if (Sum + V > Limit)
      co_return -Sum;
    Sum += V;
  }
  co_return Sum;
}

Task nested_expansions() {
  int Sum = 0;
  template for (auto V : {1, 2}) {
    template for (auto W : {10, 20}) {
      co_await Suspend{};
      Sum += V * W;
    }
  }
  co_return Sum;
}

// A parameter that is moved into the coroutine frame is used after a suspension
// point in an expansion statement.
Task parameter_after_suspension(int A, int B) {
  template for (auto V : {1, 2}) {
    co_await Suspend{};
    A += B * V;
  }
  co_return A;
}

Task yield_in_expansion() {
  template for (auto V : {5, 6, 7}) { co_yield V; }
  co_return 0;
}

template <class T> Task in_function_template(T Base) {
  T Sum = Base;
  template for (auto V : {1, 2}) {
    co_await Suspend{};
    Sum += V;
  }
  co_return Sum;
}

Task in_lambda() {
  auto L = [](int Base) -> Task {
    template for (auto V : {1, 2, 3}) {
      co_await Suspend{};
      Base += V;
    }
    co_return Base;
  };
  return L(100);
}

// A suspension point before the expansion statement builds the promise first.
Task suspension_before() {
  co_await Suspend{};
  int Sum = 0;
  template for (auto V : {4, 5}) {
    co_await Suspend{};
    Sum += V;
  }
  co_return Sum;
}

int main() {
  // run() returns 100 * the value returned + the number of resumptions. The
  // coroutine is suspended at the initial suspend point, so the first
  // resumption starts it, each 'co_await Suspend{}' then needs one resumption
  // more, and the last one runs to the end.
  // 1 + 2 + 3 = 6; 3 awaits, so 4 resumptions.
  printf("await_in_expansion %d\n", await_in_expansion().run());
  // Limit 6: 1, 3, 6 are added, then 6 + 4 > 6 returns -6 after the 4th await,
  // so 5 resumptions.
  printf("return_in_expansion_6 %d\n", return_in_expansion(6).run());
  // Limit 100: 1 + 2 + 3 + 4 = 10; 4 awaits, so 5 resumptions.
  printf("return_in_expansion_100 %d\n", return_in_expansion(100).run());
  // 1 * 10 + 1 * 20 + 2 * 10 + 2 * 20 = 90; 4 awaits, so 5 resumptions.
  printf("nested_expansions %d\n", nested_expansions().run());
  // 1 + 10 * 1 + 10 * 2 = 31; 2 awaits, so 3 resumptions.
  printf("parameter_after_suspension %d\n", parameter_after_suspension(1, 10).run());
  // Each co_yield suspends; the co_return of 0 replaces the last value yielded;
  // 3 yields, so 4 resumptions.
  printf("yield_in_expansion %d\n", yield_in_expansion().run());
  // 7 + 1 + 2 = 10; 2 awaits, so 3 resumptions.
  printf("in_function_template %d\n", in_function_template(7).run());
  // 100 + 1 + 2 + 3 = 106; 3 awaits, so 4 resumptions.
  printf("in_lambda %d\n", in_lambda().run());
  // 4 + 5 = 9; 1 + 2 awaits, so 4 resumptions.
  printf("suspension_before %d\n", suspension_before().run());
  // One suspension for each 'co_await Suspend{}' that ran: 3 + 4 + 4 + 4 + 2
  // + 0 + 2 + 3 + 3.
  printf("suspensions %d\n", Suspensions);
  return 0;
}

// CHECK: await_in_expansion 604
// CHECK-NEXT: return_in_expansion_6 -595
// CHECK-NEXT: return_in_expansion_100 1005
// CHECK-NEXT: nested_expansions 9005
// CHECK-NEXT: parameter_after_suspension 3103
// CHECK-NEXT: yield_in_expansion 4
// CHECK-NEXT: in_function_template 1003
// CHECK-NEXT: in_lambda 10604
// CHECK-NEXT: suspension_before 904
// CHECK-NEXT: suspensions 25
