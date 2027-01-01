// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// expected-no-diagnostics

// A default member initializer and a default argument are parsed when the class
// is complete. They can have everything that is interpolated.

#include <meta>

using std::meta::info;
template <class T, int N = 1> struct Holder { int value = N; constexpr Holder() {} constexpr operator int() const { return value; } };
struct S { int member; };

__macro members(int v, info type, info tmpl) {
  auto constant = constant_of(v);
  auto T = std::meta::extract<info>(constant_of(type));
  auto H = std::meta::extract<info>(constant_of(tmpl));
  return ^^{
    int expression = \(v);
    int constant = \(constant);
    int sum = 1 + \(constant) * 2, next = \(v);
    int splice = typename [:\(T):](3);
    \(T) ofType = \(T)(4);
    int ofTemplate = \(H)<int, 5>();
    int inBraces{\(v)};
    constexpr int f(int a = \(v), int b = \(constant)) const { return a * 10 + b; }
  };
}

struct Plain { members!(3, ^^int, ^^Holder); };
static_assert(Plain().expression == 3 && Plain().constant == 3);
static_assert(Plain().sum == 7 && Plain().next == 3 && Plain().splice == 3);
static_assert(Plain().ofType == 4 && Plain().ofTemplate == 5);
static_assert(Plain().inBraces == 3 && Plain().f() == 33 && Plain().f(1) == 13);

template <class T> struct InTemplate { members!(sizeof(T), ^^T, ^^Holder); };
static_assert(InTemplate<int>().constant == 4 && InTemplate<int>().sum == 9);
static_assert(InTemplate<int>().ofTemplate == 5 && InTemplate<int>().f() == 44);
