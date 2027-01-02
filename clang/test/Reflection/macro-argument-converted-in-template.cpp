// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// expected-no-diagnostics

// An argument that is interpolated into the expansion of a macro has the type
// of the parameter, also where the expansion is instantiated.

#include <meta>

struct Base { int b = 1; };
struct Derived : Base { int d = 2; };
struct Convertible { int v; constexpr operator int() const { return v; } };
constexpr int identity(int x) { return x; }

__macro asLong(long v) { return ^^{ \(v) }; }
__macro asByte(unsigned char v) { return ^^{ (\(v) + 0) }; }
__macro half(double v) { return ^^{ (\(v) / 2) }; }
__macro asBool(bool v) { return ^^{ (\(v) + 1) }; }
__macro asPointer(const char *v) { return ^^{ sizeof(\(v)) }; }
__macro asFunction(int (*v)(int)) { return ^^{ sizeof(\(v)) }; }
__macro asBase(const Base *v) { return ^^{ \(v) }; }
__macro read(int v) { return ^^{ \(v) }; }

constexpr Derived derived;
constexpr bool check(auto) {
  int r = 300;
  const int c = 5;
  Convertible u{4};
  char array[] = "abcdefghijkl";
  static_assert(__is_same(decltype(asLong!(r)), long));
  static_assert(__is_same(decltype(asLong!(c)), long));
  static_assert(__is_same(decltype(asLong!(u)), long));
  static_assert(__is_same(decltype(asBase!(&derived)), const Base *));
  static_assert(asPointer!(array) == sizeof(void *));
  static_assert(asFunction!(identity) == sizeof(void *));
  return asByte!(r) == 44 && half!(c) == 2.5 && half!(u) == 2 &&
         asBool!(r) == 2;
}
static_assert(check(1));

// Also if the parameter is of class type or a reference.
struct Text {
  int n = 0;
  constexpr Text(const char *s) { while (s[n]) ++n; }
  constexpr int size() const { return n; }
};
struct Pair { int a, b; };
struct Counter { int n = 0; constexpr int next() { return ++n; } };
__macro sizeOf(Text t) { return ^^{ (\(t)).size() }; }
__macro sizeOfReference(const Text &t) { return ^^{ (\(t)).size() }; }
__macro baseSize(Base b) { return ^^{ sizeof(\(b)) }; }
__macro second(Pair p) { return ^^{ (\(p)).b }; }
__macro longReference(const long &v) { return ^^{ sizeof(\(v)) }; }
__macro rvalue(Text &&t) { return ^^{ (\(t)).size() }; }
__macro nextOfCopy(Counter c) { return ^^{ (\(c)).next() }; }
__macro nextOf(Counter &c) { return ^^{ (\(c)).next() }; }
// An lvalue of whatever the argument is.
constexpr int &&moved(int &v) { return static_cast<int &&>(v); }
constexpr int increment(int &v) { return ++v; }
__macro incremented(auto &&v) { return ^^{ increment(\(as_lvalue(v))) }; }
__macro incrementedCopy(int v) { return ^^{ increment(\(as_lvalue(v))) }; }
__macro halfOfCopy(double v) { return ^^{ (*&\(as_lvalue(v)) / 2) }; }
__macro firstOfCopy(Pair p) { return ^^{ ((\(as_lvalue(p))).a += 1) }; }
constexpr bool copies(auto) {
  const int k = 3;
  int i = 5;
  Pair p{1, 2};
  const Pair c{3, 4};
  return incrementedCopy!(i) == 6 && i == 5 && incrementedCopy!(k) == 4 &&
         halfOfCopy!(i) == 2.5 && firstOfCopy!(p) == 2 && p.a == 1 &&
         firstOfCopy!(c) == 4 && firstOfCopy!(static_cast<Pair &&>(p)) == 2 &&
         p.a == 1;
}
static_assert(copies(1));
constexpr bool views(auto) {
  int i = 1;
  return incremented!(i) == 2 && i == 2 && incremented!(moved(i)) == 3 &&
         i == 3 && incremented!(7) == 8 && incremented!(i + 1) == 5 && i == 3;
}
static_assert(views(1));

constexpr bool classes(auto) {
  int i = 1;
  Derived d;
  Counter c;
  static_assert(baseSize!(d) == sizeof(Base) && longReference!(i) == sizeof(long));
  return sizeOf!("abc") == 3 && sizeOfReference!("abcd") == 4 &&
         rvalue!("ab") == 2 && second!({1, 2}) == 2 && nextOfCopy!(c) == 1 &&
         c.n == 0 && nextOf!(c) == 1 && c.n == 1;
}
static_assert(classes(1));

// So a constant is only read, and not captured.
template <class T> constexpr int lambdas() {
  constexpr int k = 7;
  auto none = [] { return read!(k); };
  auto copy = [=] { return read!(k); };
  static_assert(sizeof(none) == 1 && sizeof(copy) == 1);
  int (*p)() = [] { return read!(k); };
  struct Local { constexpr int get() const { return read!(k); } };
  return p() + Local().get();
}
static_assert(lambdas<int>() == 14);

constexpr int inExpansionStatement() {
  int s = 0;
  template for (constexpr int i : {1, 2}) {
    int (*p)() = [] { return read!(i); };
    s = s * 10 + p();
  }
  return s;
}
static_assert(inExpansionStatement() == 12);
