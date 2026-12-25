// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The contract specifier of an instantiated function is substituted in a
// function scope of its own, as it is when parsed. A contract that odr-uses a
// second contracted function instantiates the contract of that function while
// the first one is being substituted: both recorded their contract scope on the
// same function scope (an assertion in PushContractScope), and a generic lambda
// in a contract was the outermost function scope (an assertion in
// getStackIndexOfNearestEnclosingCaptureReadyLambda).

// A precondition that calls another contracted member of the same class
// template, instantiated from a function body.
template <class T> class Box {
public:
  constexpr bool has() const noexcept pre(true) { return true; }
  constexpr int a(const int n) noexcept pre(n > 0 && has()) { return n; }
};
constexpr int run() { Box<int> b; return b.a(1); }
static_assert(run() == 1);

// The same, instantiated with no function scope around.
static_assert(Box<char>{}.a(2) == 2);

// A postcondition with a result name that calls a second contracted member.
template <class T> struct Post {
  constexpr bool ok(int v) const noexcept pre(v >= 0) { return v >= 0; }
  constexpr int get(int v) noexcept post(r : ok(r)) { return v; }
};
constexpr int run_post() { Post<int> p; return p.get(3); }
static_assert(run_post() == 3);

// A struct and a precondition only, with a callee that takes the argument.
template <class T> struct Plain {
  constexpr int b(int n) const pre(n > -100) { return n; }
  constexpr int a(int n) const pre(b(n) > 0) { return n; }
};
constexpr int run_plain() { Plain<char> p; return p.a(4); }
static_assert(run_plain() == 4);

// A template member of a class template.
template <class T> struct Mem {
  template <class U> constexpr bool has(U) const pre(true) { return true; }
  template <class U> constexpr U a(U u) const pre(has(u)) { return u; }
};
constexpr int run_mem() { Mem<int> m; return m.a(5); }
static_assert(run_mem() == 5);

// A free function template.
template <class U> constexpr bool free_has(U) pre(true) { return true; }
template <class U> constexpr U free_a(U u) pre(free_has(u)) { return u; }
constexpr int run_free() { return free_a(6); }
static_assert(run_free() == 6);

// Three levels: each contract is instantiated from the one before it.
template <class T> struct Chain {
  constexpr bool c() const pre(true) { return true; }
  constexpr bool b() const pre(c()) { return true; }
  constexpr int a() const pre(b()) { return 7; }
};
constexpr int run_chain() { Chain<int> m; return m.a(); }
static_assert(run_chain() == 7);

// A class that is not a template: the contract of a member function is parsed at
// the end of the class, in a function scope that already is in a contract, and
// it calls a contracted member function template.
struct Late {
  template <class U> constexpr bool has(U) const pre(true) { return true; }
  constexpr int a(int n) const pre(has(n)) { return n; }
};
int run_late() { return Late{}.a(8); }

// A generic lambda with a capture default in a contract of a member template,
// instantiated from a static_assert (no function scope around) and from a
// function body.
template <class T> class Lam {
public:
  template <class U> constexpr U ref(const U u) noexcept
      pre([&](auto x) { return x < u; }(0)) { return u; }
  template <class U> constexpr U copy(const U u) noexcept
      pre([=](auto x) { return x < u; }(0)) { return u; }
  template <class U> constexpr U res(const U u) noexcept
      post(r : [&](auto x) { return x <= u; }(r)) { return u; }
  template <class U> constexpr U res_copy(const U u) noexcept
      post(r : [=](auto x) { return x <= u; }(r)) { return u; }
  template <class U> constexpr U plain(const U u) noexcept
      pre([](auto x) { return x < 5; }(0)) { return u; }
};
static_assert(Lam<char>{}.ref(2) == 2);
static_assert(Lam<char>{}.copy(2) == 2);
static_assert(Lam<char>{}.res(2) == 2);
static_assert(Lam<char>{}.res_copy(2) == 2);
static_assert(Lam<char>{}.plain(2) == 2);
constexpr int run_lam() {
  Lam<short> l;
  return l.ref(2) + l.copy(2) + l.res(2) + l.res_copy(2) + l.plain(2);
}
static_assert(run_lam() == 10);
