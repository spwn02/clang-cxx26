// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++2d -emit-llvm %s -o - | FileCheck %s
#include "Inputs/coroutine.h"

using namespace std;

// A match expression holds the cleanups of its arms until the value of the
// match is loaded: a suspension point in an arm (or in a handler of a case
// condition) branches to the cleanups from places that the load does not
// dominate, so the value has to be carried through the cleanups. The module
// was rejected by the verifier ("Instruction does not dominate all uses!"),
// which this test builds it for.

struct coro {
  struct promise_type {
    coro get_return_object();
    suspend_never initial_suspend();
    suspend_never final_suspend() noexcept;
    void return_void();
    static void unhandled_exception();
  };
};

struct A {
  ~A();
  bool await_ready();
  int await_resume() { return 8; }
  template <typename F> void await_suspend(F);
};

struct D {
  ~D();
  int m;
};

struct P { int a, b; };

extern "C" void consume(int);

// CHECK-LABEL: define {{.*}} @await_in_arm(
extern "C" coro await_in_arm(int v) {
  int x = match (v) { case _ => co_await A{}; };
  consume(x);
}

// CHECK-LABEL: define {{.*}} @await_and_temporary(
extern "C" coro await_and_temporary(int v) {
  int x = match (v) { case _ => D{v}.m + co_await A{} + D{v + 1}.m; };
  consume(x);
}

// CHECK-LABEL: define {{.*}} @await_in_one_of_two_arms(
extern "C" coro await_in_one_of_two_arms(int v) {
  int x = match (v) {
    case 0 => 5;
    case _ => D{v}.m + co_await A{};
  };
  consume(x);
}

// CHECK-LABEL: define {{.*}} @await_in_nested_match(
extern "C" coro await_in_nested_match(P p) {
  int x = match (p) {
    case [0, int v] => match (v) { case _ => co_await A{} + v; };
    case _ => 1;
  };
  consume(x);
}

// CHECK-LABEL: define {{.*}} @await_in_case_condition_handler(
extern "C" coro await_in_case_condition_handler(P p) {
  int x = 0;
  if (case [0, int v] or [int v, 0] = p)
    x = match (v) { case _ => D{v}.m + co_await A{}; };
  consume(x);
}
