// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// A declaration macro in a class template is expanded when the template is
// parsed if neither the macro nor its arguments depend on the template: names in
// the template find the members. It is expanded in each specialization if they
// do, or if the macro asks for that or for the class.

#include <meta>

namespace sm = std::meta;

__macro member(sm::token_sequence declaration) { return ^^{ \(declaration); }; }
__macro names() {
  return ^^{
    static constexpr int count = 2;
    using size = unsigned long;
    enum kind { first, second };
    struct Node { int value = 7; };
    int data = 3;
    constexpr int get() const { return data + later; }
  };
}

template <class T> struct Names {
  names!();
  T value{};
  int later = 10;
  size length() const { return count; }
  constexpr int sum() const { return data + get() + second + Node().value; }
  int array[count];
};
static_assert(Names<char>::count == 2);
static_assert(Names<char>().sum() == 3 + 13 + 1 + 7);
static_assert(sizeof(Names<int>::array) == 2 * sizeof(int));
static_assert(__is_same(decltype(Names<int>().length()), unsigned long));

// The tokens can name the template parameters.
template <class T, int N> struct Parameters {
  member!(T first[N]);
  static constexpr T first_value = 1;
  member!(static constexpr T last = first_value + N);
  constexpr int size() const { return sizeof(first); }
};
static_assert(Parameters<short, 4>().size() == 8);
static_assert(Parameters<short, 4>::last == 5);

// Every specialization has the members once.
template <class T> struct Once { member!(int x); };
static_assert(sizeof(Once<int>) == sizeof(int));
static_assert(nonstatic_data_members_of(^^Once<char>, sm::access_context::unchecked()).size() == 1);

// The access is that of the invocation.
template <class T> class Access { member!(int hidden); public: member!(int shown); };
static_assert(is_private(nonstatic_data_members_of(^^Access<int>, sm::access_context::unchecked())[0]));
static_assert(is_public(nonstatic_data_members_of(^^Access<int>, sm::access_context::unchecked())[1]));

// Partial specializations, member templates, nested and local classes.
template <class T> struct Partial;
template <class T> struct Partial<T *> {
  member!(int x = 5);
  template <class U> struct Inner {
    member!(int y = 6);
    constexpr int f() const { return y; }
  };
  constexpr int f() const { return x + Inner<char>().f(); }
};
static_assert(Partial<int *>().f() == 11);
template <class T> constexpr int local() {
  struct L { member!(int z = 4); constexpr int f() const { return z; } };
  return L().f();
}
static_assert(local<int>() == 4);

// The macro asks for the class, or to wait.
__macro number_of_members() {
  sm::info c = sm::macro_expansion_context();
  auto n = nonstatic_data_members_of(c, sm::access_context::unchecked()).size();
  return ^^{ static constexpr int number = \(n); };
}
__macro waits() {
  sm::expand_at_instantiation();
  return ^^{ static constexpr int waited = 1; };
}
template <bool B> struct Base { int b; };
template <class T> struct Asks {
  T a;
  member!(int x);
  number_of_members!();
  waits!();
  template <class Self> static constexpr int get() { return Self::number + Self::waited; }
};
static_assert(Asks<int>::number == 2);
static_assert(Asks<int>::get<Asks<int>>() == 3);

// A reflection of a member leads to the class, also if the type of the member
// does not depend on the template.
constexpr auto unchecked = sm::access_context::unchecked();
__macro siblings(sm::info r) {
  auto member = sm::extract<sm::info>(constant_of(r));
  auto n = nonstatic_data_members_of(parent_of(member), unchecked).size();
  return ^^{ static constexpr int number = \(n); };
}
template <class T> struct Siblings { T a; int b; siblings!(^^b); };
static_assert(Siblings<int>::number == 2);
template <class T> struct OfStatic {
  T a;
  static constexpr int c = 1;
  static constexpr sm::info r = ^^c;
  siblings!(r);
};
static_assert(OfStatic<int>::number == 1);
template <class T> struct Outer {
  T a; int b;
  struct Inner { siblings!(^^b); };
};
static_assert(Outer<int>::Inner::number == 2);

__macro bases(sm::info r) {
  auto member = sm::extract<sm::info>(constant_of(r));
  return ^^{ static constexpr int number = \(bases_of(parent_of(member), unchecked).size()); };
}
struct Empty1 {};
struct Empty2 {};
template <class... T> struct Bases : T... { int b; bases!(^^b); };
static_assert(Bases<Empty1, Empty2>::number == 2);

__macro getter(sm::info r) {
  auto member = sm::extract<sm::info>(constant_of(r));
  return ^^{ constexpr int get() const { return this->[:\(member):]; } };
}
template <class T> struct Getter { int b = 4; getter!(^^b); };
static_assert(Getter<int>().get() == 4);

__macro width(sm::info r) {
  auto member = sm::extract<sm::info>(constant_of(r));
  return ^^{ static constexpr int number = \(bit_size_of(member)); };
}
template <class T> struct Width { int b : sizeof(T); width!(^^b); };
static_assert(Width<int>::number == 4 && Width<char>::number == 1);

__macro address(sm::info r) {
  auto member = sm::extract<sm::info>(constant_of(r));
  return ^^{ static constexpr const int *pointer = \(&sm::extract<const int &>(member)); };
}
template <class T> struct Address { static constexpr int f = 1; address!(^^f); };
static_assert(Address<int>::pointer == &Address<int>::f);

// The value of a constant of the class can depend on what the class has.
consteval int siblingsOf(sm::info r) {
  return nonstatic_data_members_of(parent_of(r), unchecked).size();
}
__macro value(int v) { return ^^{ static constexpr int number = \(constant_of(v)); }; }
__macro optional(bool b) {
  if (sm::extract<bool>(constant_of(b)))
    return ^^{ int extra; };
  return ^^{};
}
template <class T> struct Constant {
  T a; int b;
  static constexpr int n = siblingsOf(^^b);
  static constexpr bool many = siblingsOf(^^b) >= 2;
  value!(n == 2 ? 5 : 6);
  optional!(many);
};
static_assert(Constant<int>::number == 5 && sizeof(Constant<int>) == 3 * sizeof(int));

// Wherever it is named.
struct Config { int n; sm::info c = sm::current_class(); };
consteval int count(Config c) { return nonstatic_data_members_of(c.c, unchecked).size(); }
template <class T> struct InMatch { T a; int b; value!(match (1) { case _ => siblingsOf(^^b); }); };
static_assert(InMatch<int>::number == 2);
template <class T> struct InRequirement {
  T a; int b;
  static constexpr int n = siblingsOf(^^b);
  value!(requires { requires n == 2; } ? 5 : 6);
};
static_assert(InRequirement<int>::number == 5);
template <class T> struct InInitializer { T a; int b; value!(count(Config{1})); };
static_assert(InInitializer<int>::number == 2);

// A local class can name a constant of the function.
__macro enumerator(int v) { return ^^{ enum { number = \(constant_of(v)) }; }; }
template <class T> constexpr int ofFunction() {
  constexpr int k = 3;
  const int m = 4;
  struct L { enumerator!(k); };
  struct M { enumerator!(m); };
  struct N { enumerator!(k ? k : m); };
  static_assert(N::number == 3);
  return L::number * 10 + M::number;
}
static_assert(ofFunction<int>() == 34);
constexpr int ofExpansionStatement() {
  int s = 0;
  template for (constexpr int i : {1, 2}) {
    constexpr int k = i * 3;
    struct L { enumerator!(k); };
    s += L::number;
  }
  return s;
}
static_assert(ofExpansionStatement() == 9);

// So can what asks for the context in a default argument.
consteval int here(sm::access_context c = sm::access_context::current()) {
  return nonstatic_data_members_of(c.scope(), unchecked).size();
}
template <class T> struct Here { T a; int b; value!(here()); };
static_assert(Here<int>::number == 2);
__macro byDefault(int v = nonstatic_data_members_of(sm::current_class(), unchecked).size()) {
  return ^^{ static constexpr int number = \(constant_of(v)); };
}
template <class T> struct ByDefault { T a; int b; byDefault!(); };
static_assert(ByDefault<int>::number == 2);

// A class or namespace that is not a template is known.
__macro members(sm::info r) {
  auto entity = sm::extract<sm::info>(constant_of(r));
  return ^^{ static constexpr int number = \((int)members_of(entity, unchecked).size()); };
}
struct Plain { using type = int; template <class U> void f(); static_assert(true); };
namespace scope { template <class> struct A; using type = int; int i; }
template <class T> struct Known {
  struct OfClass { members!(^^Plain); };
  struct OfNamespace { members!(^^scope); };
};
static_assert(Known<int>::OfNamespace::number == 3);
static_assert(Known<int>::OfClass::number == members_of(^^Plain, unchecked).size());

// An expression macro in the class waits as well, and its argument is not a
// value of the program.
__macro length(sm::info r) {
  auto member = sm::extract<sm::info>(constant_of(r));
  return ^^{ \((int)identifier_of(member).size()) };
}
template <class T> struct Lengths {
  int count;
  int inInitializer = length!(^^count);
  int inBraces{length!(^^count)};
  static int n;
  int f(int x = length!(^^count)) { return x; }
  Lengths() {}
};
template <class T> int Lengths<T>::n = length!(^^count);
int lengths() { Lengths<int> l; return l.inInitializer + l.inBraces + l.f() + l.n; }

// So do tokens that name a template parameter, once they are parsed.
__macro maybe(sm::token_sequence condition, sm::token_sequence declaration) {
  if (test_expression(condition))
    return ^^{ \(declaration); };
  return ^^{};
}
struct HasF { int f(); };
template <class T> struct Maybe { int y; maybe!(T().f(), int x); };
static_assert(sizeof(Maybe<HasF>) == 2 * sizeof(int));
static_assert(sizeof(Maybe<Empty1>) == sizeof(int));

// A class that is still the pattern of another after the first instantiation:
// the expansion waits for the next.
// (A local class has no static data members.)
__macro number_as_member() {
  auto n = nonstatic_data_members_of(sm::macro_expansion_context(), unchecked).size();
  return ^^{ int number = \(n); };
}
constexpr auto generic = [](auto x) {
  return [](auto y) {
    struct L { int a; int b; number_as_member!(); };
    return L().number;
  }(1L);
};
static_assert(generic(1) == 2);
template <class T> constexpr int genericInTemplate() {
  return [](auto y) { struct L { T a; number_as_member!(); }; return L().number; }(1L);
}
static_assert(genericInTemplate<int>() == 1);

// What is wrong in the expansion is reported for the template, once.
template <class T> struct Wrong {
  member!(Unknown x); // expected-error {{unknown type name 'Unknown'}} expected-note {{in member declarations injected into 'Wrong'}}
};
