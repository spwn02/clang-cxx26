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

// What is wrong in the expansion is reported for the template, once.
template <class T> struct Wrong {
  member!(Unknown x); // expected-error {{unknown type name 'Unknown'}} expected-note {{in member declarations injected into 'Wrong'}}
};
