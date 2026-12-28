// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// Two local classes of the same name, each in the do-expression of another
// default argument of a function template: the function that has the default
// arguments was the function of both, without a number that tells them apart, and
// the member function of one was the member function of the other.

// CHECK: 12 12 12 12 12

template <class T> int f(int x = do { struct L { int g() const { return 1; } }; do_return L{}.g(); }, int y = do { struct L { int g() const { return 2; } }; do_return L{}.g(); }) { return x * 10 + y; }
template <class T> int m(int x = match (1) -> int { case int q => do { struct L { int g() const { return 1; } }; do_return L{}.g(); }; }, int y = match (1) -> int { case int q => do { struct L { int g() const { return 2; } }; do_return L{}.g(); }; }) { return x * 10 + y; }
struct S { template <class T> S(T, int x = match (1) -> int { case int q => do { struct L { int g() const { return 1; } }; do_return L{}.g(); }; }, int y = match (1) -> int { case int q => do { struct L { int g() const { return 2; } }; do_return L{}.g(); }; }) : v(x * 10 + y) {} int v; };
int k() { return [](int x = match (1) -> int { case int q => do { struct L { int g() const { return 1; } }; do_return L{}.g(); }; }, int y = match (1) -> int { case int q => do { struct L { int g() const { return 2; } }; do_return L{}.g(); }; }) { return x * 10 + y; }(); }
int k2() { return [](int x = do { struct L { int g() const { return 1; } }; do_return L{}.g(); }, int y = do { struct L { int g() const { return 2; } }; do_return L{}.g(); }) { return x * 10 + y; }(); }
extern "C" int printf(const char *, ...);
int main() { printf("%d %d %d %d %d\n", f<int>(), m<int>(), S(1).v, k(), k2()); }
