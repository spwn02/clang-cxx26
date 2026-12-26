// RUN: %clangxx -std=c++23 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++23 -O2 %s -o %t
// RUN: %t

// The name of a non-static data member in an unevaluated operand of the
// declaration of a static member function ([expr.prim.id.general]p4) is the
// type of the member, and nothing of the member is read: the functions are
// declared with the types of the members, and called.

template <class T, class U> struct Same { static constexpr bool value = false; };
template <class T> struct Same<T, T> { static constexpr bool value = true; };

struct Plain {
  long v;
  char c[3];
  static auto get() -> decltype(v) { return 3; }
  static auto size() -> decltype(sizeof(v)) { return sizeof(v); }
  static auto elem(int i) -> decltype(c[0]) & { static char data[3] = {10, 20, 30}; return data[i]; }
  static int plus(int a) noexcept(noexcept(v + 1)) { return a + 2; }
  static auto sum() -> decltype(v + c[0]) { return 40; }
};
static_assert(Same<decltype(Plain::get()), long>::value);
static_assert(Same<decltype(Plain::size()), decltype(sizeof(0))>::value);
static_assert(Same<decltype(Plain::sum()), long>::value);
static_assert(noexcept(Plain::plus(1)));

template <class T>
struct Boxed {
  T v;
  T arr[2];
  static auto get() -> decltype(v) { return T(7); }
  static auto width() noexcept(sizeof(v) > 1) -> decltype(sizeof(arr)) { return sizeof(arr); }
  template <class U> static auto mix(U u) -> decltype(v + u) { return T(1) + u; }
};
static_assert(Same<decltype(Boxed<char>::get()), char>::value);
static_assert(Same<decltype(Boxed<short>::mix(1L)), long>::value);
static_assert(noexcept(Boxed<int>::width()));
static_assert(!noexcept(Boxed<char>::width()));

struct Operators {
  int v;
  static auto operator()(int a) -> decltype(v) { return a + 1; }
  static auto operator[](int a) -> decltype(v) { return a + 2; }
};

int main() {
  int local = [] {
    struct L {
      int v;
      static auto a() -> decltype(v) { return 5; }
      static auto b() noexcept(noexcept(v)) -> decltype(v + 1L) { return 6; }
    };
    static_assert(Same<decltype(L::a()), int>::value);
    static_assert(Same<decltype(L::b()), long>::value);
    return L::a() + int(L::b());
  }();
  if (local != 11)
    return 1;
  if (Plain::get() != 3)
    return 2;
  if (Plain::size() != sizeof(long))
    return 3;
  if (Plain::elem(1) != 20)
    return 4;
  if (Plain::plus(5) != 7)
    return 5;
  if (Plain::sum() != 40)
    return 6;
  if (Boxed<short>::get() != 7)
    return 7;
  if (Boxed<int>::width() != 2 * sizeof(int))
    return 8;
  if (Boxed<char>::mix(2) != 3)
    return 9;
  if (Operators::operator()(1) != 2 || Operators::operator[](1) != 3)
    return 10;
  return 0;
}
