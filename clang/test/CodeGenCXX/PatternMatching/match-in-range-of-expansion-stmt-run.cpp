// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// The object that holds the subject of a match in the range of an expansion
// statement lives as long as the range does.
extern "C" int printf(const char *, ...);
struct R { int a[3]; constexpr R(int n) : a{n, n + 1, n + 2} {} constexpr ~R() { a[0] = a[1] = a[2] = 1000; } constexpr const int *begin() const { return a; } constexpr const int *end() const { return a + 3; } };
struct Q { static constexpr int z[3] = {1, 2, 3}; int v; constexpr Q(int v) : v(v) {} constexpr ~Q() { v = 99; } constexpr const int *begin() const { return z; } constexpr const int *end() const { return z + 3; } };
struct D { int x, y; constexpr D(int a) : x(a), y(a + 1) {} constexpr ~D() { x = y = 99; } };
constexpr int xl() { int r = 0; template for (int i : match (Q(1)) -> const Q & { case const Q &x => x; }) { r += i; } return r; }
constexpr int xd() { int r = 0; template for (int i : match (D(1)) -> const D & { case const D &x => x; }) { r += i; } return r; }
template <class T> constexpr int txd() { int r = 0; template for (int i : match (T(1)) -> const T & { case const T &x => x; }) { r += i; } return r; }
#define T(e, v) static_assert(e == v); { int x = e; if (x != v) { printf(#e " = %d, not %d\n", x, v); bad = 1; } }
int main() { int bad = 0; T(xl(), 6) T(xd(), 3) T(txd<D>(), 3) return bad; }
