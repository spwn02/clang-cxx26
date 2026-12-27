// RUN: %clang_cc1 -std=c++29 -fsyntax-only -fcxx-exceptions -fexceptions -verify %s

// The diagnostics of a suspension point in the body of an expansion statement
// ('template for') are the ones that the same suspension point in a loop has:
// the body has a declaration context of its own that is not a function, and the
// check of where a suspension point may appear took it for a context outside
// a function and said so for every one of them, instead of what is wrong with
// the function around it.

#include "Inputs/std-coroutine.h"

struct Task {
  struct promise_type {
    Task get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};

constexpr Task constexpr_function() {
  template for (auto V : {1, 2}) {
    co_await std::suspend_never{}; // expected-error {{'co_await' cannot be used in a constexpr function}}
  }
  co_return; // expected-error {{'co_return' cannot be used in a constexpr function}}
}

Task return_and_await() {
  template for (auto V : {1, 2}) {
    co_await std::suspend_never{}; // expected-note {{function is a coroutine due to use of 'co_await' here}}
  }
  return {}; // expected-error {{return statement not allowed in coroutine; did you mean 'co_return'?}}
}

Task unevaluated() {
  template for (auto V : {1, 2}) {
    (void)sizeof(co_await std::suspend_never{}); // expected-error {{'co_await' cannot be used in an unevaluated context}}
  }
  co_return;
}

Task in_handler() {
  try {
  } catch (...) {
    template for (auto V : {1, 2}) {
      co_await std::suspend_never{}; // expected-error {{'co_await' cannot be used in the handler of a try block}}
    }
  }
  co_return;
}

// A lambda whose return type is deduced cannot be a coroutine.
auto deduced = [] {
  template for (auto V : {1, 2}) {
    co_await std::suspend_never{}; // expected-error {{'co_await' cannot be used in a function with a deduced return type}}
  }
  return 0;
};

// A function that is a coroutine is accepted.
Task valid() {
  template for (auto V : {1, 2}) {
    co_await std::suspend_never{};
  }
  co_return;
}
