// UNSUPPORTED: system-windows
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=enforce %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=enforce -O1 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=enforce -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=enforce -fno-exceptions %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=enforce -fno-exceptions -O2 %s -o %t
// RUN: %t

// P2900R14 [basic.contract.eval]p13: if the contract-violation handler returns
// normally and the evaluation semantic is enforce, the program is
// contract-terminated (p9: std::terminate or std::abort is called, or execution
// is terminated; no further execution steps occur). The handler here returns
// normally: what follows the violated assertion is not executed, at any
// optimization level, for a precondition, a postcondition and a
// contract_assert, for a predicate that exits via an exception, with and
// without exceptions. The call of the handler was followed by an unreachable
// instruction: execution went on at -O0 into what follows the call (the code
// after the assertion, or whatever the block was followed by), and the
// optimizer was free to do anything at all with the rest.
//
// Each case runs in a process of its own; a case that is not terminated
// reports it.

#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static int pipe_fds[2];

// The handler returns normally and reports that it was called.
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  write(pipe_fds[1], "H", 1);
}

static int failed = 0;

template <class F>
static void expect_terminated(const char *name, F body) {
  if (pipe(pipe_fds) != 0)
    abort();
  pid_t pid = fork();
  if (pid == 0) {
    body();
    // Not terminated by the violation.
    write(pipe_fds[1], "C", 1);
    _exit(42);
  }
  close(pipe_fds[1]);
  char seen[8] = {};
  ssize_t n = read(pipe_fds[0], seen, sizeof seen - 1);
  close(pipe_fds[0]);
  int status = 0;
  waitpid(pid, &status, 0);
  bool Terminated = !(WIFEXITED(status) && WEXITSTATUS(status) == 42);
  bool HandlerCalledOnce = n == 1 && seen[0] == 'H';
  if (!Terminated || !HandlerCalledOnce) {
    ++failed;
    printf("FAIL %s: %s, handler output \"%s\"\n", name,
           Terminated ? "terminated" : "went on after the violation", seen);
  }
}

// The same assertion holding: the handler is not called, the program goes on.
template <class F>
static void expect_continues(const char *name, F body) {
  if (pipe(pipe_fds) != 0)
    abort();
  pid_t pid = fork();
  if (pid == 0) {
    body();
    write(pipe_fds[1], "C", 1);
    _exit(42);
  }
  close(pipe_fds[1]);
  char seen[8] = {};
  read(pipe_fds[0], seen, sizeof seen - 1);
  close(pipe_fds[0]);
  int status = 0;
  waitpid(pid, &status, 0);
  if (!(WIFEXITED(status) && WEXITSTATUS(status) == 42) || seen[0] != 'C' ||
      seen[1] != 0) {
    ++failed;
    printf("FAIL %s: did not go on, output \"%s\"\n", name, seen);
  }
}

int global = 0;

int pre_violated(int q) pre(q > 0) { global = 1; return q; }
int post_violated(int q) post(r : r > 100) { return q; }
int assert_violated(int q) {
  contract_assert(q > 0);
  global = 2;
  return q;
}
int several(int q) pre(q > 0) pre(q < 10) post(r : r != 5) { return q; }
struct S {
  int m(int q) pre(q > 0) { return q; }
  static int s(int q) pre(q > 0) { return q; }
};
template <class T>
T templated(T q) pre(q > 0) { return q; }
int in_lambda(int q) {
  return [](int a) pre(a > 0) { return a; }(q);
}
int in_noexcept(int q) noexcept pre(q > 0) { return q; }
// Anything that follows the call must not run: a call that is not removed.
int observe_side_effects = 0;
[[gnu::noinline]] int side_effect() { return ++observe_side_effects; }
int followed_by_call(int q) pre(q > 0) { return side_effect(); }
#if __cpp_exceptions
int throws(int) { throw 1; }
int predicate_throws(int q) pre(throws(q) > 0) { return q; }
#endif

int main() {
  expect_terminated("pre", [] { pre_violated(-1); });
  expect_terminated("post", [] { post_violated(1); });
  expect_terminated("contract_assert", [] { assert_violated(-1); });
  expect_terminated("several, the first", [] { several(-1); });
  expect_terminated("several, the second", [] { several(20); });
  expect_terminated("several, the postcondition", [] { several(5); });
  expect_terminated("member", [] { S().m(-1); });
  expect_terminated("static member", [] { S::s(-1); });
  expect_terminated("template", [] { templated(-1); });
  expect_terminated("template, other type", [] { templated(-1.5); });
  expect_terminated("lambda", [] { in_lambda(-1); });
  expect_terminated("noexcept", [] { in_noexcept(-1); });
  expect_terminated("followed by a call", [] { followed_by_call(-1); });
#if __cpp_exceptions
  expect_terminated("predicate exits via an exception",
                    [] { predicate_throws(1); });
#endif

  expect_continues("pre holds", [] { pre_violated(1); });
  expect_continues("post holds", [] { post_violated(101); });
  expect_continues("contract_assert holds", [] { assert_violated(1); });
  expect_continues("several hold", [] { several(3); });
  expect_continues("member holds", [] { S().m(1); });
  expect_continues("lambda holds", [] { in_lambda(1); });

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
