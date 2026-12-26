// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s
// expected-no-diagnostics

// A macro that asks std::meta about the entity around its invocation, invoked
// in a class template, used to assert in clang: the entity is the template's
// dependent class, and building a specialization from it (is_class_type,
// display_string_of, substitute) reached a null declaration or a dependent
// body. The expansion waits for the instantiation, where the class is known.

#include <meta>
#include <type_traits>

namespace sm = std::meta;

__macro enclosing_is_class() {
  return ^^{ \(sm::is_class_type(sm::parent_of(sm::macro_expansion_context()))) };
}
__macro enclosing_name_length() {
  return ^^{ \(sm::display_string_of(sm::parent_of(sm::macro_expansion_context())).size()) };
}
__macro enclosing_is_namespace() {
  return ^^{ \(sm::is_namespace(sm::parent_of(sm::macro_expansion_context()))) };
}
__macro enclosing_is_class_by_substitute() {
  return ^^{ \(sm::extract<bool>(sm::substitute(
      ^^std::is_class_v, {sm::parent_of(sm::macro_expansion_context())}))) };
}

template <class T> struct CT {
  constexpr bool is_class() { return enclosing_is_class!(); }
  constexpr unsigned name_length() { return enclosing_name_length!(); }
  constexpr bool by_substitute() { return enclosing_is_class_by_substitute!(); }
};
static_assert(CT<int>().is_class());
static_assert(CT<int>().name_length() == 7);   // "CT<int>"
static_assert(CT<int>().by_substitute());

// A class template nested in a class template.
template <class T> struct Outer {
  template <class U> struct In {
    constexpr bool is_class() { return enclosing_is_class!(); }
  };
};
static_assert(Outer<int>::In<char>().is_class());

// A lambda in a member of a class template: the entity is the closure type.
template <class T> struct WithLambda {
  constexpr bool is_class() { return [] { return enclosing_is_class!(); }(); }
};
static_assert(WithLambda<int>().is_class());

// A function template: the entity is a namespace.
template <class T> constexpr bool in_function_template() {
  return enclosing_is_namespace!();
}
static_assert(in_function_template<int>());

// Ordinary constant evaluation in a template, with no macro, asks the same
// metafunctions about a declaration of the template body whose type is not
// dependent. Waiting for the instantiation is for the pattern of a class, not
// for the variable: the evaluation succeeds in the template itself.
template <auto R> constexpr bool is_variable_v = sm::is_variable(R);

template <class T> bool local_static_is_variable() {
  static int x = 0;
  constexpr bool b = sm::extract<bool>(sm::substitute(^^is_variable_v, {sm::reflect_constant(^^x)}));
  static_assert(b);
  return b;
}
template bool local_static_is_variable<int>();

template <class T> bool local_static_in_never_instantiated_template() {
  static int y = 0;
  constexpr bool b = sm::extract<bool>(sm::substitute(^^is_variable_v, {sm::reflect_constant(^^y)}));
  static_assert(b);
  return b;
}
