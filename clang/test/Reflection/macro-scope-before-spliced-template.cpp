// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 -Xclang -verify %s

// A scope that is written in front of a template that a macro splices in,
// `ns::\(^^ns::B)<int>`, has nothing to qualify. It made the compiler assert
// (the template name did not carry the scope that the type being built did).
// The name of the template is now looked up in the scope like the name of a
// type written after it (see macro-scope-before-spliced-type.cpp):
//
//  - the scope must hold a template of that name ("no template named ... in
//    ...");
//  - that template must be the spliced one: a different template of the same
//    name is an error, not a silent replacement.
//
// When both hold, the construct means the spliced template. The scope may be a
// namespace, a class, the global scope, or a spliced type, and is followed by a
// template-argument-list, a member (`::type`) or a template template argument.

#include <meta>
#include <type_traits>

// ---------------------------------------------------------------------------
// A template that is spliced in after a scope: `ns::\(^^ns::B)<int>`. The name
// of the template is looked up in the scope.

namespace tmpl {
template <class T>
struct B {
  using type = T;
  T t;
};
template <class T>
using A = B<T>;
struct Holder {
  template <class T>
  struct Inner {
    using type = T;
  };
};
} // namespace tmpl

namespace tmpl_other {
template <class T>
struct B {
  T t;
};
} // namespace tmpl_other

namespace tmpl_imported {
using tmpl::B;
} // namespace tmpl_imported

template <class T>
struct GlobalB {
  using type = T;
};

template <template <class> class>
struct TemplateParameterUser {};

macro template_in_scope() {
  return ^^{ static_cast<tmpl::\(^^tmpl::B)<int>*>(nullptr) };
}

macro template_in_global_scope() {
  return ^^{ static_cast<::\(^^GlobalB)<int>*>(nullptr) };
}

macro alias_template_in_scope() {
  return ^^{ static_cast<tmpl::\(^^tmpl::A)<int>*>(nullptr) };
}

macro template_through_using_declaration() {
  return ^^{ static_cast<tmpl_imported::\(^^tmpl::B)<int>*>(nullptr) };
}

macro template_in_class_scope() {
  return ^^{ static_cast<tmpl::Holder::\(^^tmpl::Holder::Inner)<int>*>(nullptr) };
}

macro template_after_type_scope() {
  return ^^{ static_cast<\(^^tmpl::Holder)::\(^^tmpl::Holder::Inner)<int>*>(nullptr) };
}

macro template_member_type() {
  return ^^{ static_cast<typename tmpl::\(^^tmpl::B)<int>::type*>(nullptr) };
}

macro template_nested_name_specifier() {
  return ^^{ static_cast<tmpl::\(^^tmpl::B)<int>::type*>(nullptr) };
}

macro template_in_declaration() {
  return ^^{ tmpl::\(^^tmpl::B)<int> object{}; };
}

macro template_in_expression() {
  return ^^{ sizeof(tmpl::\(^^tmpl::B)<int>{}) };
}

macro template_as_template_argument() {
  return ^^{ sizeof(TemplateParameterUser<tmpl::\(^^tmpl::B)>) };
}

macro template_absent_in_scope() {
  return ^^{ static_cast<tmpl::\(^^GlobalB)<int>*>(nullptr) };
}

macro template_absent_in_class_scope() {
  return ^^{ static_cast<\(^^tmpl::Holder)::\(^^GlobalB)<int>*>(nullptr) };
}

macro template_other_in_scope() {
  return ^^{ static_cast<tmpl::\(^^tmpl_other::B)<int>*>(nullptr) };
}

macro template_other_in_declaration() {
  return ^^{ tmpl::\(^^tmpl_other::B)<int> object{}; };
}

macro template_other_before_member_type() {
  return ^^{ static_cast<typename tmpl::\(^^tmpl_other::B)<int>::type*>(nullptr) };
}

macro template_absent_as_template_argument() {
  return ^^{ sizeof(TemplateParameterUser<tmpl::\(^^GlobalB)>) };
}

void template_in_scope_accepted() {
  static_assert(std::is_same_v<decltype(template_in_scope!()), tmpl::B<int> *>);
  static_assert(std::is_same_v<decltype(template_in_global_scope!()), GlobalB<int> *>);
  static_assert(std::is_same_v<decltype(alias_template_in_scope!()), tmpl::B<int> *>);
  static_assert(std::is_same_v<decltype(template_through_using_declaration!()), tmpl::B<int> *>);
  static_assert(std::is_same_v<decltype(template_in_class_scope!()), tmpl::Holder::Inner<int> *>);
  static_assert(std::is_same_v<decltype(template_after_type_scope!()), tmpl::Holder::Inner<int> *>);
  static_assert(std::is_same_v<decltype(template_member_type!()), int *>);
  static_assert(std::is_same_v<decltype(template_nested_name_specifier!()), int *>);
  template_in_declaration!();
  static_assert(template_in_expression!() == sizeof(tmpl::B<int>));
  static_assert(template_as_template_argument!() == sizeof(TemplateParameterUser<tmpl::B>));
}

void template_absent_from_scope() {
  (void)template_absent_in_scope!(); // expected-error {{no template named 'GlobalB' in namespace 'tmpl'}}
  (void)template_absent_in_class_scope!(); // expected-error {{no template named 'GlobalB' in 'tmpl::Holder'}}
  (void)template_absent_as_template_argument!(); // expected-error {{no template named 'GlobalB' in namespace 'tmpl'}}
}

void template_other_than_the_one_in_scope() {
  (void)template_other_in_scope!(); // expected-error {{'B' in namespace 'tmpl' denotes the template 'tmpl::B', not the spliced template 'tmpl_other::B'}}
  template_other_in_declaration!(); // expected-error {{'B' in namespace 'tmpl' denotes the template 'tmpl::B', not the spliced template 'tmpl_other::B'}}
  (void)template_other_before_member_type!(); // expected-error {{'B' in namespace 'tmpl' denotes the template 'tmpl::B', not the spliced template 'tmpl_other::B'}}
}


// A scope that depends on a template parameter: see macro-scope-before-spliced-type.cpp.
macro dependent_scope_before_template() {
  return ^^{ static_cast<U::\(^^tmpl::B)<int>*>(nullptr) };
}

template <class U>
void dependent_scope_before_template_in_function_template() {
  (void)dependent_scope_before_template!(); // expected-error {{the spliced template 'tmpl::B' cannot follow a scope that depends on a template parameter}}
}
