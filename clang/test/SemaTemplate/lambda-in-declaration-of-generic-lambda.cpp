// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A lambda-expression in the declaration of a generic lambda (the trailing
// return type, the exception specification) that is in a function template:
// the arguments of the template parameters of the call operator are not known
// while the lambda that encloses it is made, so the call of the inner lambda
// stays to be resolved with the specialization of the call operator (it was
// resolved at once, with no argument deduced for 'y', and the compiler crashed
// with a null type).

template <class T, class U> struct Same { static constexpr bool value = false; };
template <class T> struct Same<T, T> { static constexpr bool value = true; };

// In the trailing return type.
template <class T> int trailing_return() {
  auto f = [](auto x) -> decltype([](auto y) { return y; }(1L)) { return 1; };
  static_assert(Same<decltype(f(1)), long>::value);
  return f(1);
}

// A closure type that is not generic.
template <class T> int trailing_return_plain_inner() {
  auto f = [](auto x) -> decltype([] { return 1L; }()) { return 1; };
  static_assert(Same<decltype(f(1)), long>::value);
  return f(1);
}

// With an inner lambda that has a template parameter list of its own, and an
// outer one that has an explicit template parameter list.
template <class T> int explicit_template_parameters() {
  auto f = [](auto x) -> decltype([]<class V>(V y) { return y; }(1L)) { return 1; };
  static_assert(Same<decltype(f(1)), long>::value);
  auto g = []<class U>(U x) -> decltype([](auto y) { return y; }(1L)) { return 1; };
  static_assert(Same<decltype(g(1)), long>::value);
  return f(1) + g(1);
}

// With an inner lambda that is generic in a lambda that is generic.
template <class T> int nested_twice() {
  auto f = [](auto x) -> decltype([](auto y) { return [](auto z) { return z; }(y); }(1L)) {
    return 1;
  };
  static_assert(Same<decltype(f(1)), long>::value);
  return f(1);
}

// With a pack, and with a lambda that is not generic between the two.
template <class T> int pack_in_inner() {
  auto f = [](auto x) -> decltype([](auto... ys) { return sizeof...(ys); }(1, 2, 3)) { return 1; };
  static_assert(Same<decltype(f(1)), decltype(sizeof(0))>::value);
  return f(1);
}
template <class T> int not_generic_between() {
  auto f = [](auto x) -> decltype([] { return [](auto y) { return y; }(1L); }()) { return 1; };
  static_assert(Same<decltype(f(1)), long>::value);
  return f(1);
}

// Depending on the arguments of the function template, and on those of the call.
template <class T> int depends_on_the_template() {
  auto f = [](auto x) -> decltype([](auto y) { return y; }(T{})) { return 1; };
  static_assert(Same<decltype(f(1)), T>::value);
  return f(1);
}
template <class T> int depends_on_the_call() {
  auto f = [](auto x) -> decltype([](auto y) { return y; }(x)) { return 1; };
  static_assert(Same<decltype(f(1)), int>::value);
  static_assert(Same<decltype(f('a')), char>::value);
  return f(1) + f('a');
}
template <class T> int sizeof_of_the_argument() {
  auto f = [](auto x) -> decltype([](auto y) { return sizeof(y); }(1)) { return 1; };
  static_assert(Same<decltype(f(1)), unsigned long>::value);
  return f(1);
}

// In the exception specification and in the requires-clause.
template <class T> int exception_specification() {
  auto f = [](auto x) noexcept([](auto y) { return true; }(1)) { return 1; };
  static_assert(noexcept(f(1)));
  return f(1);
}
template <class T> int requires_clause() {
  auto f = [](auto x) requires([](auto y) { return sizeof(y) == 4; }(1)) { return 1; };
  return f(1);
}

// Called with several types, in a member function of a class template, in a
// variable template, and not as the declaration of a variable.
template <class T> int several_arguments() {
  auto f = [](auto x) -> decltype([](auto y) { return y; }(1L)) { return 1; };
  return f(1) + f('a') + f(2.0);
}
template <class T> struct Class {
  int member() {
    auto f = [](auto x) -> decltype([](auto y) { return y; }(1L)) { return 1; };
    static_assert(Same<decltype(f(1)), long>::value);
    return f(1);
  }
};
template <class T> auto variable = [](auto x) -> decltype([](auto y) { return y; }(1L)) { return 1; };
template <class T> int called_at_once() {
  return [](auto x) -> decltype([](auto y) { return y; }(1L)) { return 1; }(1);
}

// A lambda that is not in a function template, a lambda that is not generic,
// a lambda in the parameter type: as they were.
inline auto not_in_a_template = [](auto x) -> decltype([](auto y) { return y; }(1L)) { return 1; };
static_assert(Same<decltype(not_in_a_template(1)), long>::value);
template <class T> int outer_not_generic() {
  auto f = [](int x) -> decltype([](auto y) { return y; }(1L)) { return 1; };
  static_assert(Same<decltype(f(1)), long>::value);
  return f(1);
}
template <class T> int parameter_type() {
  auto f = [](auto x, decltype([](auto y) { return y; }(1L)) z) { return z; };
  static_assert(Same<decltype(f(1, 2)), long>::value);
  auto g = [](auto x, decltype([] { return 1; }()) z) { return z; };
  static_assert(Same<decltype(g(1, 2)), int>::value);
  return f(1, 2) + g(1, 2);
}

int use() {
  return trailing_return<int>() + trailing_return_plain_inner<int>() +
         explicit_template_parameters<int>() + nested_twice<int>() +
         pack_in_inner<int>() + not_generic_between<int>() +
         depends_on_the_template<short>() + depends_on_the_call<int>() +
         sizeof_of_the_argument<int>() + exception_specification<int>() +
         requires_clause<int>() + several_arguments<int>() +
         several_arguments<char>() + Class<int>{}.member() + variable<int>(1) +
         called_at_once<int>() + not_in_a_template(1) +
         outer_not_generic<int>() + parameter_type<int>();
}
