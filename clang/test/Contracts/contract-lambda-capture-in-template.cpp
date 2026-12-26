// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The function-contract-specifier-seq of a lambda is substituted with the
// lambda, when the template that encloses the lambda is instantiated, as its
// body is: it names the captures of the lambda and the variables and parameters
// of the enclosing function, which cannot be found once the instantiation of
// that function is over, and it can only capture from the lambda's own scope.
// The specifier was substituted when the call operator was first used, in a
// plain function scope: a capture of the lambda aborted the compiler (a
// cast<CapturingScopeInfo> assertion in Sema::tryCaptureVariable), a lambda
// that outlived the enclosing instantiation had nothing to look the captured
// variable up in, and the specifier of a generic lambda was lost altogether.
// Every value is computed by hand, and checked in a constant expression, where
// a violated contract is an error.

// A capture by copy, by reference, a capture default, an init-capture.
namespace Captures {
template <class T> constexpr int copy(T) {
  int n = 3;
  auto l = [n](int a) pre(a > n) { return a + n; };
  return l(4);                       // 4 > 3: 4 + 3
}
static_assert(copy(1) == 7);
static_assert(copy(1L) == 7);

template <class T> constexpr int ref(T) {
  int n = 3;
  auto l = [&n](int a) pre(a > n) { return a + n; };
  return l(5);                       // 5 > 3: 5 + 3
}
static_assert(ref('c') == 8);

template <class T> constexpr int default_copy(T) {
  int n = 3;
  auto l = [=](int a) pre(a > n) { return a * n; };
  return l(4);                       // 4 > 3: 4 * 3
}
static_assert(default_copy(1) == 12);

template <class T> constexpr int default_ref(T) {
  int n = 3;
  auto l = [&](int a) pre(a > n) { return a - n; };
  return l(10);                      // 10 > 3: 10 - 3
}
static_assert(default_ref(1) == 7);

template <class T> constexpr int init_capture(T) {
  int n = 3;
  auto l = [m = n + 1](int a) pre(a < m) { return m - a; };
  return l(3);                       // 3 < 4: 4 - 3
}
static_assert(init_capture(1) == 1);

template <class T> constexpr int init_capture_ref(T) {
  int n = 3;
  auto l = [&m = n](int a) pre(a < m) { return m - a; };
  return l(1);                       // 1 < 3: 3 - 1
}
static_assert(init_capture_ref(1) == 2);

// Several captures, a parameter of the enclosing function, a parameter of
// the lambda.
template <class T> constexpr T several(T p) {
  T n = 2;
  auto l = [n, p](T a) pre(a > n + p) { return a + p; };
  return l(10);                      // 10 > 2 + 3: 10 + 3
}
static_assert(several(3) == 13);
static_assert(several(3L) == 13L);

// A variable that is not odr-used is not captured.
template <class T> constexpr int not_odr_used(T) {
  constexpr int k = 5;
  auto l = [](int a) pre(a < k) { return k - a; };
  return l(2);                       // 2 < 5: 5 - 2
}
static_assert(not_odr_used(1) == 3);

// Another capture of the lambda that the contract does not name.
template <class T> constexpr int other_capture(T) {
  int n = 3, m = 100;
  auto l = [n, m](int a) pre(a > n) { return a + m; };
  return l(4);                       // 4 > 3: 4 + 100
}
static_assert(other_capture(1) == 104);
} // namespace Captures

// The result name of a postcondition, a deduced and a declared result type.
namespace Post {
template <class T> constexpr int deduced(T) {
  int n = 3;
  auto l = [n](int a) post(r : r > n) { return a + n; };
  return l(1);                       // 1 + 3 = 4 > 3
}
static_assert(deduced(1) == 4);

template <class T> constexpr int declared(T) {
  int n = 3;
  auto l = [n](int a) -> int post(r : r > n) { return a + n; };
  return l(2);                       // 2 + 3 = 5 > 3
}
static_assert(declared(1) == 5);

template <class T> constexpr int both(T) {
  int n = 3;
  auto l = [&n](const int a) pre(a > 0) post(r : r == a + n) { return a + n; };
  return l(2);                       // 2 > 0; 2 + 3 = 5
}
static_assert(both(1) == 5);

// A postcondition and a precondition that name a parameter of the lambda that
// has a type that depends on the template.
template <class T> constexpr T dependent_parameter(T v) {
  T n = 3;
  auto l = [n](const T a) pre(a > n) post(r : r == a) { return a; };
  return l(v);
}
static_assert(dependent_parameter(5) == 5);
static_assert(dependent_parameter(6L) == 6L);
} // namespace Post

// The contract_assert of the body, and the specifier together.
namespace Assertion {
template <class T> constexpr int body(T) {
  int n = 3;
  auto l = [n](int a) pre(a > 0) { contract_assert(a > n); return a - n; };
  return l(4);                       // 4 > 0; 4 > 3: 4 - 3
}
static_assert(body(1) == 1);
} // namespace Assertion

// A generic lambda: its contract specifier is lost with the lambda that is
// instantiated for the call operator template.
namespace Generic {
template <class T> constexpr int copy(T) {
  int n = 3;
  auto l = [n](auto a) pre(a > n) { return a + n; };
  return l(4);                       // 4 > 3: 4 + 3
}
static_assert(copy(1) == 7);

template <class T> constexpr auto several_calls(T) {
  int n = 3;
  auto l = [n](auto a) pre(a > n) { return a + n; };
  return l(4) + l(4L) + (int)l(4.5); // 7 + 7 + 7
}
static_assert(several_calls(1) == 21);

template <class T> constexpr int ref(T) {
  int n = 3;
  auto l = [&](auto a) pre(a > n) { return a * n; };
  return l(4);                       // 12
}
static_assert(ref(1) == 12);

template <class T> constexpr int post_result(T) {
  int n = 3;
  auto l = [n](auto a) post(r : r > n) { return a + n; };
  return l(1);                       // 4
}
static_assert(post_result(1) == 4);

template <class T> constexpr int init_capture(T) {
  int n = 3;
  auto l = [m = n + 1](auto a) pre(a < m) { return m - a; };
  return l(1);                       // 1 < 4: 4 - 1
}
static_assert(init_capture(1) == 3);

// A generic lambda in a function that is not a template.
constexpr int not_a_template() {
  int n = 3;
  auto l = [n](auto a) pre(a > n) { return a + n; };
  return l(4);
}
static_assert(not_a_template() == 7);

constexpr int not_a_template_init_capture() {
  int n = 3;
  auto l = [m = n](auto a) pre(a > m) { return a + m; };
  return l(4);
}
static_assert(not_a_template_init_capture() == 7);
} // namespace Generic

// A lambda that outlives the instantiation of the function that made it: the
// variable it captured is gone, and the contract is not substituted on a use.
namespace Outlives {
template <class T> constexpr auto make(T) {
  int n = 3;
  return [n](int a) pre(a > n) { return a + n; };
}
static_assert(make(1)(4) == 7);

template <class T> constexpr auto make_generic(T) {
  int n = 3;
  return [n](auto a) pre(a > n) { return a + n; };
}
static_assert(make_generic(1)(4) == 7);
static_assert(make_generic(1)(4L) == 7L);

template <class T> constexpr auto make_init(T) {
  int n = 3;
  return [m = n + 1](const int a) pre(a < m) post(r : r == m - a) { return m - a; };
}
static_assert(make_init(1)(3) == 1);

template <class T> constexpr auto make_default(T v) {
  return [=](const int a) pre(a > 0) post(r : r == a + v) { return a + v; };
}
static_assert(make_default(5)(2) == 7);
} // namespace Outlives

// Two instantiations: each lambda has captures of its own.
namespace Instantiations {
template <class T> constexpr T twice(T v) {
  T n = v;
  auto l = [n](T a) pre(a >= n) { return a - n; };
  return l(v + 1) + l(v + 2);        // 1 + 2
}
static_assert(twice(3) == 3);
static_assert(twice(300L) == 3L);
static_assert(twice<short>(7) == 3);
} // namespace Instantiations

// Nested lambdas, each with a contract that names the captures of its own.
namespace Nested {
template <class T> constexpr int nested(T) {
  int n = 3;
  auto outer = [n](int a) pre(a > 0) {
    auto inner = [n, a](int b) pre(b > n + a) { return b - n - a; };
    return inner(10);                // 10 > 3 + 1: 10 - 3 - 1
  };
  return outer(1);
}
static_assert(nested(1) == 6);

template <class T> constexpr int nested_generic(T) {
  int n = 3;
  auto outer = [n](auto a) pre(a > 0) {
    auto inner = [n, a](auto b) pre(b > n + a) { return b - n - a; };
    return inner(10);
  };
  return outer(1);
}
static_assert(nested_generic(1) == 6);

template <class T> constexpr int nested_default(T) {
  int n = 3;
  auto outer = [&](int a) pre(a > 0) {
    auto inner = [&](int b) pre(b > n + a) { return b - n - a; };
    return inner(10);
  };
  return outer(2);                   // 10 > 3 + 2: 10 - 3 - 2
}
static_assert(nested_default(1) == 5);
} // namespace Nested

// A lambda in a member function of a class template and of a member template,
// that captures 'this'.
namespace Members {
template <class T> struct W {
  int base = 10;
  constexpr int by_this() const {
    auto l = [this](int a) pre(a > base) { return a + base; };
    return l(11);                    // 11 > 10: 11 + 10
  }
  constexpr int by_copy_this() const {
    auto l = [*this](int a) pre(a > base) { return a + base; };
    return l(12);                    // 12 + 10
  }
  constexpr int by_default() const {
    auto l = [=, this](int a) pre(a > 0) { return a + base; };
    return l(2);                     // 2 + 10
  }
  constexpr int generic() const {
    auto l = [this](auto a) pre(a > base) { return a + base; };
    return l(13);                    // 13 + 10
  }
  constexpr int local_and_this() const {
    int n = 5;
    auto l = [this, n](int a) pre(a > n + base) { return a - n - base; };
    return l(20);                    // 20 > 15: 20 - 5 - 10
  }
  template <class U> constexpr int member_template(U u) const {
    U n = 5;
    auto l = [this, n, u](int a) pre(a > n + u + base) { return a - n - u - base; };
    return l(30);                    // 30 > 5 + 2 + 10: 30 - 17
  }
  template <class U> constexpr int member_template_generic(U u) const {
    U n = 5;
    auto l = [this, n, u](auto a) pre(a > n + u + base) { return a - n - u - base; };
    return l(30);
  }
  constexpr int outlives() const {
    return make()(11);               // 11 > 10: 11 + 10
  }
  constexpr auto make() const {
    return [this](int a) pre(a > base) { return a + base; };
  }
};
static_assert(W<int>{}.by_this() == 21);
static_assert(W<int>{}.by_copy_this() == 22);
static_assert(W<char>{}.by_default() == 12);
static_assert(W<int>{}.generic() == 23);
static_assert(W<int>{}.local_and_this() == 5);
static_assert(W<int>{}.member_template(2) == 13);
static_assert(W<int>{}.member_template_generic(2) == 13);
static_assert(W<int>{}.outlives() == 21);

struct M {
  int base = 10;
  template <class U> constexpr int f(U u) const {
    auto l = [this, u](int a) pre(a > base + u) { return a + base + u; };
    return l(20);                    // 20 > 12: 20 + 10 + 2
  }
};
static_assert(M{}.f(2) == 32);
} // namespace Members

// A pack of captures, an init-capture that is a pack.
namespace Packs {
template <class... Ts> constexpr int sum(Ts... ts) {
  auto l = [... xs = ts](int a) pre(a > 0) { return (a + ... + xs); };
  return l(1);
}
static_assert(sum(2, 3) == 6);

template <class... Ts> constexpr int pack_copy(Ts... ts) {
  auto l = [ts...](int a) pre(a > sizeof...(ts)) { return (a + ... + ts); };
  return l(5);
}
static_assert(pack_copy(2, 3) == 10);
} // namespace Packs

// A lambda in a variable template and in a default argument.
namespace Others {
template <class T> constexpr int vt = [] {
  int n = 3;
  auto l = [n](int a) pre(a > n) { return a + n; };
  return l(4);
}();
static_assert(vt<int> == 7);

template <class T> constexpr int defarg(T, int v = [] {
  int n = 3;
  auto l = [n](int a) pre(a > n) { return a + n; };
  return l(4);
}()) { return v; }
static_assert(defarg(1) == 7);
} // namespace Others
