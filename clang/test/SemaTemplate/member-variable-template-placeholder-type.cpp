// RUN: %clang_cc1 -std=c++14 -Wno-c++17-extensions -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++17 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// The type of a constexpr static data member template that is declared with a
// placeholder is deduced from the initializer, which is instantiated when the
// type is needed: in an unevaluated operand too. The type was left undeduced
// for a member of a class template ('decltype' was 'const auto', and an
// assertion failed for 'sizeof').

template <class K> struct A {
  template <class T> static constexpr auto v = K{};
  template <class T> static constexpr auto w = sizeof(T) + sizeof(K);
  template <class T> static constexpr decltype(auto) d = (K{});
  template <class T> static const auto c = T{};
  template <class T> static constexpr auto p = K{};
  template <class T> static constexpr auto p<T *> = 'c';
  template <class T> static constexpr const auto *q = &v<T>;
  template <class T> struct B { template <class U> static constexpr auto n = K{} + T{} + U{}; };
};
static_assert(__is_same(decltype(A<long>::v<int>), const long));
static_assert(sizeof(A<long>::v<char>) == 8);
static_assert(__is_same(decltype(A<long>::w<int>), const __SIZE_TYPE__));
static_assert(__is_same(decltype((A<long>::v<short>)), const long &));
static_assert(__is_same(decltype(A<long>::d<int>), const long));
static_assert(__is_same(decltype(A<long>::c<int>), const int));
static_assert(__is_same(decltype(A<long>::p<int>), const long));
static_assert(__is_same(decltype(A<long>::p<int *>), const char));
static_assert(__is_same(decltype(A<long>::q<int>), const long *const));
static_assert(__is_same(decltype(A<char>::B<short>::n<long>), const long));
static_assert(noexcept(A<int>::v<int>));
template <class T, class U> struct same { static constexpr bool value = false; };
template <class T> struct same<T, T> { static constexpr bool value = true; };
template <class T> constexpr bool in_template() {
  return same<decltype(A<T>::template v<int>), const T>::value &&
         sizeof(A<T>::template v<long>) == sizeof(T);
}
static_assert(in_template<char>() && in_template<double>());
static_assert(A<long>::v<int> == 0 && A<int>::w<int> == 8);
