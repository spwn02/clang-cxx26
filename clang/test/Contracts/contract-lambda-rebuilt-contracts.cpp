// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The contract specifier of a function is made again for a definition that
// redeclares it without contracts, and for a function whose return type is
// deduced; a lambda in a predicate is then made again with it.
//
// 1. The contract of such a lambda (a postcondition with a result name) named
//    its result through the result name of the original lambda, which does not
//    belong to the new call operator: 'r' was a variable of an enclosing
//    function that the lambda could not capture, and the postcondition was
//    lost.
// 2. The explicit capture of a parameter by a lambda in a predicate, for a
//    function declared in a namespace, was not recorded (the parameter was
//    taken for one of no function, as the one of a function of the global
//    namespace is while the specifier is parsed, but only when the context was
//    the global namespace): the use of the parameter was then an implicit
//    capture of a lambda with no capture-default.
//
// Every value is computed by hand and checked in a constant expression, where
// a violated contract is an error.

// 1. The postcondition of a lambda in a predicate that is made again.
namespace Postcondition {
constexpr int f(int x) pre([](const int a) post(r: r > 0) { return a; }(x) > 0);
constexpr int f(int x) { return x; }
static_assert(f(5) == 5);

constexpr auto h(int x) pre([](const int a) post(r: r > 0) { return a; }(x) > 0) post(q: q > 0) { return x; }
static_assert(h(6) == 6);

// The postcondition of the lambda is still there: a value that violates it is
// not a constant expression.
constexpr int g(int x) pre([](const int a) post(r: r > 10) { return a; }(x) > 0); // expected-error {{contract failed during execution of constexpr function}} expected-note {{in call to '[](const int a)}}
constexpr int g(int x) { return x; }
static_assert(g(11) == 11);
constexpr int violated = g(5); // expected-error {{constexpr variable 'violated' must be initialized by a constant expression}} expected-note {{in call to 'g(5)'}}
}

// 2. The capture of a parameter by a lambda in a predicate, in a namespace.
namespace Captures {
// By copy and by reference, a copy and a reference of the second parameter,
// the capture-defaults, an init-capture.
constexpr int copy(int x) pre([x](int a) { return a != x; }(x - 1));
constexpr int copy(int x) { return x; }
static_assert(copy(5) == 5);

constexpr int ref(int x) pre([&x](int a) { return a != x; }(x - 1));
constexpr int ref(int x) { return x; }
static_assert(ref(5) == 5);

constexpr int second(int x, int y) pre([y](int a) { return a != y; }(x));
constexpr int second(int x, int y) { return x + y; }
static_assert(second(5, 6) == 11);

constexpr int by_copy_default(int x) pre([=](int a) { return a != x; }(x - 1));
constexpr int by_copy_default(int x) { return x; }
static_assert(by_copy_default(5) == 5);

constexpr int init(int x) pre([y = x](int a) { return a != y; }(x - 1));
constexpr int init(int x) { return x; }
static_assert(init(5) == 5);

// The lambda has a contract of its own that names the capture.
constexpr int inner(int x) pre([x](int a) pre(a != x) { return a < 100; }(x - 1));
constexpr int inner(int x) { return x; }
static_assert(inner(5) == 5);

// A template, whose specifier is instantiated.
template <class T> constexpr int tmpl(T x) pre([x](int a) pre(a != x) { return a < 100; }(x - 1)) { return x; }
static_assert(tmpl(5) == 5);
template <class T> constexpr int tmpl_ref(T x) pre([&x](int a) { return a != x; }(x - 1)) { return x; }
static_assert(tmpl_ref(5) == 5);

// The capture is of the parameter: a violated predicate is still one.
constexpr int violates(int x) pre([x](int a) { return a == x; }(x - 1)); // expected-error {{contract failed during execution of constexpr function}}
constexpr int violates(int x) { return x; }
constexpr int violated = violates(5); // expected-error {{constexpr variable 'violated' must be initialized by a constant expression}} expected-note {{in call to 'violates(5)'}}
}

// The kinds of namespace.
namespace {
constexpr int f(int x) pre([x](int a) { return a != x; }(x - 1));
constexpr int f(int x) { return x; }
static_assert(f(5) == 5);
}
namespace Outer::Inner {
constexpr int f(int x) pre([x](int a) { return a != x; }(x - 1));
constexpr int f(int x) { return x; }
static_assert(f(5) == 5);
}
extern "C++" {
constexpr int linkage(int x) pre([x](int a) { return a != x; }(x - 1));
constexpr int linkage(int x) { return x; }
static_assert(linkage(5) == 5);
}
// A function that is declared in a namespace and defined outside of it, and
// one that follows another function.
namespace Declared {
constexpr int f(int x) pre([x](int a) { return a != x; }(x - 1));
constexpr int other(int x) { return x; }
constexpr int again(int x) pre([x](int a) { return a != x; }(x - 1));
}
constexpr int Declared::f(int x) { return x; }
constexpr int Declared::again(int x) { return x; }
static_assert(Declared::f(5) == 5 && Declared::again(5) == 5);
// The global namespace, as before.
constexpr int global(int x) pre([x](int a) { return a != x; }(x - 1));
constexpr int global(int x) { return x; }
static_assert(global(5) == 5);
