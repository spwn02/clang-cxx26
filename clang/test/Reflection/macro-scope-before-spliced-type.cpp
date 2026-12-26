// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 -Xclang -verify %s

// A scope that is written in front of a type that a macro splices in has
// nothing to qualify. It used to be dropped without a diagnostic, for any
// type: `static_cast<ns::\(type_of(v))&&>(\(v))` accepted `ns::` whatever type
// the splice produced, whereas the direct spelling `static_cast<ns::G&&>(p)`
// is diagnosed. The scope is now looked up like the name of the type written
// after it:
//
//  - the spliced type must be named by a plain identifier: a class, an
//    enumeration, a typedef or alias name, or a name brought in by a
//    using-declaration. A builtin, a pointer, a reference, a function type, a
//    template specialization or an unnamed class has no name to look up;
//  - the scope must hold a type of that name ("no type named ... in ...");
//  - that type must be the spliced one. A different type of the same name is an
//    error, not a silent replacement of the spliced type.
//
// When all of that holds, the construct means the spliced type. The same holds
// for a scope in front of a nested-name-specifier (`ns::\(T)::member`), for a
// typename-specifier (`typename ns::\(T)`), and for the global scope.
//
// The scope may itself be a spliced type, `\(^^ns::S)::\(^^T)`, which is looked
// up the same way in every form of type-id and expression. In a class, the name
// of the class is its constructor and not a type (`ns::S::\(S)`, as for the
// direct spelling `ns::S::S`), with a warning for the direct spelling when
// `typename` precedes it.
//
// An error in an expansion is reported at the invocation, with an "expanded
// from macro" note into the body that -verify does not see.
//
// Each form is in its own function so that a regression names the form.

#include <meta>
#include <type_traits>

namespace ns {
struct S {
  int x;
  static int sm;
  using type = int;
  struct In {
    static int in_sm;
  };
};
union U {
  int i;
};
enum E { e0 };
enum class EC { a };
template <class T>
struct B {
  T t;
};
using Alias = S;
typedef S TD;
namespace inner {
struct N {
  static int n_sm;
};
} // namespace inner
} // namespace ns

namespace imported {
using ns::S;
using ns::Alias;
} // namespace imported

// A different type with the name of a type in `ns`.
namespace other {
struct S {
  int y;
};
} // namespace other

namespace shadowing {
struct G {
  int w;
};
} // namespace shadowing

struct G {
  int g;
  static int sm;
};

struct {
  int u;
} unnamed_object;

template <class T>
macro cast_in_ns(T &&value) {
  return ^^{ static_cast<ns::\(type_of(value))&&>(\(value)) };
}

template <class T>
macro cast_in_typename_ns(T &&value) {
  return ^^{ static_cast<typename ns::\(type_of(value))&&>(\(value)) };
}

template <class T>
macro cast_in_global(T &&value) {
  return ^^{ static_cast<::\(type_of(value))&&>(\(value)) };
}

template <class T>
macro cast_in_imported(T &&value) {
  return ^^{ static_cast<imported::\(type_of(value))&&>(\(value)) };
}

template <class T>
macro cast_in_class(T &&value) {
  return ^^{ static_cast<ns::S::\(type_of(value))&&>(\(value)) };
}

template <class T>
macro member_of_scoped(T &&value) {
  return ^^{ ns::\(type_of(value))::sm };
}

template <class T>
macro member_of_scoped_class(T &&value) {
  return ^^{ ns::S::\(type_of(value))::in_sm };
}

template <class T>
macro member_type_of_scoped(T &&value) {
  return ^^{ static_cast<typename ns::\(type_of(value))::type>(0) };
}

template <class T>
macro value_of_scoped(T &&value) {
  return ^^{ ns::\(type_of(value)){} };
}

template <class T>
macro copy_of_scoped(T &&value) {
  return ^^{ ns::\(type_of(value)) copy = \(value); };
}

template <class T>
macro pointer_to_scoped(T &&value) {
  return ^^{ ns::\(type_of(value)) *pointer = &\(value); };
}

// The name is in the scope and denotes the spliced type: the scope means
// nothing more, and the construct means the spliced type.
void named_struct(ns::S p) {
  static_assert(std::is_same_v<decltype(cast_in_ns!(p)), ns::S &&>);
}

void named_const_struct(const ns::S p) {
  static_assert(std::is_same_v<decltype(cast_in_ns!(p)), const ns::S &&>);
}

void named_union(ns::U p) {
  static_assert(std::is_same_v<decltype(cast_in_ns!(p)), ns::U &&>);
}

void named_enum(ns::E p) {
  static_assert(std::is_same_v<decltype(cast_in_ns!(p)), ns::E &&>);
}

void named_scoped_enum(ns::EC p) {
  static_assert(std::is_same_v<decltype(cast_in_ns!(p)), ns::EC &&>);
}

// type_of removes the outermost alias: the spliced type is the class, whose
// name `S` is in `ns`.
void named_through_alias(ns::Alias p) {
  static_assert(std::is_same_v<decltype(cast_in_ns!(p)), ns::S &&>);
}

void named_through_typedef(ns::TD p) {
  static_assert(std::is_same_v<decltype(cast_in_ns!(p)), ns::S &&>);
}

// The name is found in the scope through a using-declaration.
void named_through_using_declaration(imported::S p) {
  static_assert(std::is_same_v<decltype(cast_in_imported!(p)), ns::S &&>);
}

void named_in_global_scope(G p) {
  static_assert(std::is_same_v<decltype(cast_in_global!(p)), G &&>);
}

void named_in_class_scope(ns::S::In p) {
  static_assert(std::is_same_v<decltype(cast_in_class!(p)), ns::S::In &&>);
}

void named_with_typename(ns::S p) {
  static_assert(std::is_same_v<decltype(cast_in_typename_ns!(p)), ns::S &&>);
}

// A scope in front of a nested-name-specifier, a declaration, a functional cast
// and a value: the same lookup, and the type is used.
void named_nested_name_specifier(ns::S p) {
  static_assert(std::is_same_v<decltype(member_of_scoped!(p)), int>);
}

void named_nested_name_specifier_in_class(ns::S::In p) {
  static_assert(std::is_same_v<decltype(member_of_scoped_class!(p)), int>);
}

void named_member_type(ns::S p) {
  static_assert(std::is_same_v<decltype(member_type_of_scoped!(p)), int>);
}

void named_value(ns::S p) {
  static_assert(std::is_same_v<decltype(value_of_scoped!(p)), ns::S>);
}

void named_declaration(ns::S p) {
  copy_of_scoped!(p);
}

void named_pointer_declaration(ns::S p) {
  pointer_to_scoped!(p);
}

// The name is not in the scope: the diagnostic of the direct spelling
// `static_cast<ns::G&&>(p)`.
void absent_struct(G p) {
  (void)cast_in_ns!(p); // expected-error {{no type named 'G' in namespace 'ns'}}
}

void absent_struct_in_class_scope(G p) {
  (void)cast_in_class!(p); // expected-error {{no type named 'G' in 'ns::S'}}
}

void absent_struct_with_typename(G p) {
  (void)cast_in_typename_ns!(p); // expected-error {{no type named 'G' in namespace 'ns'}}
}

void absent_struct_in_nested_name_specifier(G p) {
  (void)member_of_scoped!(p); // expected-error {{no type named 'G' in namespace 'ns'}} expected-note {{in expansion of expression macro 'member_of_scoped<G &>'}}
}

void absent_struct_in_declaration(G p) {
  copy_of_scoped!(p); // expected-error {{no type named 'G' in namespace 'ns'}}
}

void absent_struct_in_value(G p) {
  (void)value_of_scoped!(p); // expected-error {{no type named 'G' in namespace 'ns'}}
}

void absent_in_global_scope(ns::S p) {
  (void)cast_in_global!(p); // expected-error {{no type named 'S' in the global namespace}}
}

// The spliced type has no name to look up in the scope.
void scope_in_front_of_int(int p) {
  (void)cast_in_ns!(p); // expected-error {{the spliced type 'int' cannot follow a scope: it is not a plain type name that can be looked up in namespace 'ns'}}
}

void scope_in_front_of_long(long p) {
  (void)cast_in_ns!(p); // expected-error {{the spliced type 'long' cannot follow a scope: it is not a plain type name that can be looked up in namespace 'ns'}}
}

void scope_in_front_of_pointer(ns::S *p) {
  (void)cast_in_ns!(p); // expected-error {{the spliced type 'ns::S *' cannot follow a scope: it is not a plain type name that can be looked up in namespace 'ns'}}
}

void scope_in_front_of_reference(ns::S &p) {
  (void)cast_in_ns!(p); // expected-error {{the spliced type 'ns::S &' cannot follow a scope: it is not a plain type name that can be looked up in namespace 'ns'}}
}

void scope_in_front_of_function_pointer(void (*p)(int)) {
  (void)cast_in_ns!(p); // expected-error {{the spliced type 'void (*)(int)' cannot follow a scope: it is not a plain type name that can be looked up in namespace 'ns'}}
}

// `ns::B` names a template, not the specialization `B<int>`.
void scope_in_front_of_template_specialization(ns::B<int> p) {
  (void)cast_in_ns!(p); // expected-error {{the spliced type 'ns::B<int>' cannot follow a scope: a class template specialization is not a plain type name that can be looked up in namespace 'ns'}}
}

// A name for the specialization, written in the scope, is a plain name.
namespace ns {
typedef B<int> BI;
} // namespace ns

macro scope_in_front_of_name_of_specialization() {
  return ^^{ static_cast<ns::\(^^ns::BI)*>(nullptr) };
}

void scope_in_front_of_typedef_of_template_specialization() {
  static_assert(std::is_same_v<decltype(scope_in_front_of_name_of_specialization!()), ns::B<int> *>);
}

void scope_in_front_of_unnamed_class(decltype(unnamed_object) p) {
  (void)cast_in_ns!(p); // expected-error {{cannot follow a scope: it is not a plain type name that can be looked up in namespace 'ns'}}
}

void scope_in_front_of_int_with_typename(int p) {
  (void)cast_in_typename_ns!(p); // expected-error {{the spliced type 'int' cannot follow a scope}}
}

// A scope in front of a nested-name-specifier that is not a type: the scope is
// diagnosed, and no name is looked up in the type after it.
void scope_in_front_of_int_nested_name_specifier(int p) {
  (void)member_of_scoped!(p); // expected-error {{the spliced type 'int' cannot follow a scope}} expected-note {{in expansion of expression macro 'member_of_scoped<int &>'}}
}

// The scope has a type of that name, and it is another type: the stricter
// reading, an error, not a silent replacement of the spliced type.
void other_type_of_the_same_name(other::S p) {
  (void)cast_in_ns!(p); // expected-error {{'S' in namespace 'ns' denotes the type 'ns::S', not the spliced type 'other::S'}}
}

void other_type_in_typename(other::S p) {
  (void)cast_in_typename_ns!(p); // expected-error {{'S' in namespace 'ns' denotes the type 'ns::S', not the spliced type 'other::S'}}
}

void other_type_in_nested_name_specifier(other::S p) {
  (void)member_of_scoped!(p); // expected-error {{'S' in namespace 'ns' denotes the type 'ns::S', not the spliced type 'other::S'}} expected-note {{in expansion of expression macro 'member_of_scoped<other::S &>'}}
}

void other_type_in_global_scope(shadowing::G p) {
  (void)cast_in_global!(p); // expected-error {{'G' in the global namespace denotes the type 'G', not the spliced type 'shadowing::G'}}
}

// In a function template the macro is expanded at the instantiation, with the
// type of each instantiation.
template <class U>
void in_function_template(U p) {
  (void)cast_in_ns!(p); // expected-error {{no type named 'G' in namespace 'ns'}} expected-error {{the spliced type 'int' cannot follow a scope: it is not a plain type name that can be looked up in namespace 'ns'}}
}

void instantiate_with_named_type() { in_function_template(ns::S{}); }
void instantiate_with_absent_type() { in_function_template(G{}); }   // expected-note {{in instantiation of function template specialization 'in_function_template<G>' requested here}}
void instantiate_with_int() { in_function_template(1); }             // expected-note {{in instantiation of function template specialization 'in_function_template<int>' requested here}}

// A splice that does not produce a type is an error as before: the scope does
// not change that.
macro scope_in_front_of_namespace_reflection() {
  return ^^{ static_cast<ns::\(^^ns)>(0) };
}

macro scope_in_front_of_value() {
  return ^^{ static_cast<ns::\(3)>(0) };
}

void non_type_splices() {
  (void)scope_in_front_of_namespace_reflection!(); // expected-error {{expected a type}} expected-error {{expected '>'}} expected-note {{to match this '<'}} expected-note {{in expansion of expression macro 'scope_in_front_of_namespace_reflection'}}
  (void)scope_in_front_of_value!(); // expected-error {{expected a type}} expected-error {{expected '>'}} expected-note {{to match this '<'}} expected-note {{in expansion of expression macro 'scope_in_front_of_value'}}
}

// A reflection of a type that is spliced with the same scope.
macro splice_of_reflected_type() {
  return ^^{ static_cast<ns::\(^^ns::S)*>(nullptr) };
}

macro splice_of_reflected_absent_type() {
  return ^^{ static_cast<ns::\(^^G)*>(nullptr) };
}

void reflected_types() {
  static_assert(std::is_same_v<decltype(splice_of_reflected_type!()), ns::S *>);
  (void)splice_of_reflected_absent_type!(); // expected-error {{no type named 'G' in namespace 'ns'}}
}

// ---------------------------------------------------------------------------
// A type as the scope in front of the spliced type: `\(^^ns::S)::\(^^T)`. It is
// looked up in every form of type-id and expression, not only in those that
// start with a name.

namespace ns {
struct Outer {
  struct Mid {
    struct Deep {
      int d;
    };
  };
};
} // namespace ns

struct Holder {
  struct Inner {
    int a;
  };
};

namespace unrelated {
struct Inner {
  int b;
};
} // namespace unrelated

macro type_scope_same() {
  return ^^{ static_cast<\(^^ns::S)::\(^^ns::S::In)*>(nullptr) };
}

macro type_scope_chain() {
  return ^^{ static_cast<\(^^ns::Outer)::\(^^ns::Outer::Mid)::\(^^ns::Outer::Mid::Deep)*>(nullptr) };
}

macro type_scope_mixed_with_names() {
  return ^^{ static_cast<ns::Outer::\(^^ns::Outer::Mid)::Deep*>(nullptr) };
}

macro type_scope_then_name_then_type() {
  return ^^{ static_cast<\(^^ns::Outer)::Mid::\(^^ns::Outer::Mid::Deep)*>(nullptr) };
}

macro type_scope_nested_name_specifier() {
  return ^^{ \(^^ns::S)::\(^^ns::S::In)::in_sm };
}

macro type_scope_declaration() {
  return ^^{ \(^^ns::S)::\(^^ns::S::In) *pointer = nullptr; };
}

macro type_scope_functional_cast() {
  return ^^{ sizeof(\(^^ns::S)::\(^^ns::S::In){}) };
}

macro type_scope_sizeof() {
  return ^^{ sizeof(\(^^ns::S)::\(^^ns::S::In)) };
}

macro type_scope_absent() {
  return ^^{ static_cast<\(^^ns::S)::\(^^G)*>(nullptr) };
}

macro type_scope_int() {
  return ^^{ static_cast<\(^^ns::S)::\(^^int)*>(nullptr) };
}

macro type_scope_other_type() {
  return ^^{ static_cast<\(^^Holder)::\(^^unrelated::Inner)*>(nullptr) };
}

macro type_scope_specialization() {
  return ^^{ static_cast<\(^^ns::S)::\(^^ns::B<int>)*>(nullptr) };
}

macro type_scope_absent_in_typename() {
  return ^^{ static_cast<typename \(^^ns::S)::\(^^G)*>(nullptr) };
}

macro type_scope_absent_in_sizeof() {
  return ^^{ sizeof(\(^^ns::S)::\(^^G)) };
}

macro type_scope_absent_in_declaration() {
  return ^^{ \(^^ns::S)::\(^^G) *pointer = nullptr; };
}

macro type_scope_absent_in_functional_cast() {
  return ^^{ \(^^ns::S)::\(^^G)() };
}

macro type_scope_absent_in_new() {
  return ^^{ new \(^^ns::S)::\(^^G) };
}

macro type_scope_absent_in_chain() {
  return ^^{ static_cast<\(^^ns::Outer)::\(^^ns::Outer::Mid)::\(^^G)*>(nullptr) };
}

macro type_scope_absent_before_nested_name() {
  return ^^{ static_cast<\(^^ns::Outer)::\(^^G)::\(^^ns::Outer::Mid::Deep)*>(nullptr) };
}

macro type_scope_absent_after_name() {
  return ^^{ static_cast<\(^^ns::Outer)::Mid::\(^^G)*>(nullptr) };
}

macro type_scope_absent_in_alias() {
  return ^^{ using Alias = \(^^ns::S)::\(^^G); };
}

macro type_scope_absent_in_parameter() {
  return ^^{ void function(\(^^ns::S)::\(^^G) parameter); };
}

macro type_scope_absent_in_catch() {
  return ^^{ try {} catch (\(^^ns::S)::\(^^G) &) {} };
}

void type_scope_accepted() {
  static_assert(std::is_same_v<decltype(type_scope_same!()), ns::S::In *>);
  static_assert(std::is_same_v<decltype(type_scope_chain!()), ns::Outer::Mid::Deep *>);
  static_assert(std::is_same_v<decltype(type_scope_mixed_with_names!()), ns::Outer::Mid::Deep *>);
  static_assert(std::is_same_v<decltype(type_scope_then_name_then_type!()), ns::Outer::Mid::Deep *>);
  static_assert(std::is_same_v<decltype(type_scope_nested_name_specifier!()), int>);
  static_assert(type_scope_functional_cast!() == sizeof(ns::S::In));
  static_assert(type_scope_sizeof!() == sizeof(ns::S::In));
  type_scope_declaration!();
}

void type_scope_absent_type() {
  (void)type_scope_absent!(); // expected-error {{no type named 'G' in 'ns::S'}}
}

void type_scope_int_type() {
  (void)type_scope_int!(); // expected-error {{the spliced type 'int' cannot follow a scope: it is not a plain type name that can be looked up in 'ns::S'}}
}

void type_scope_other_type_of_the_name() {
  (void)type_scope_other_type!(); // expected-error {{'Inner' in 'Holder' denotes the type 'Holder::Inner', not the spliced type 'unrelated::Inner'}}
}

void type_scope_specialization_type() {
  (void)type_scope_specialization!(); // expected-error {{the spliced type 'ns::B<int>' cannot follow a scope: a class template specialization is not a plain type name that can be looked up in 'ns::S'}}
}

// The same diagnostic in every form that used to accept the scope silently or
// to reject the declaration.
void type_scope_absent_everywhere() {
  (void)type_scope_absent_in_typename!(); // expected-error {{no type named 'G' in 'ns::S'}}
  (void)type_scope_absent_in_sizeof!(); // expected-error {{no type named 'G' in 'ns::S'}}
  type_scope_absent_in_declaration!(); // expected-error {{no type named 'G' in 'ns::S'}}
  (void)type_scope_absent_in_functional_cast!(); // expected-error {{no type named 'G' in 'ns::S'}}
  (void)type_scope_absent_in_new!(); // expected-error {{no type named 'G' in 'ns::S'}}
  (void)type_scope_absent_in_chain!(); // expected-error {{no type named 'G' in 'ns::Outer::Mid'}}
  (void)type_scope_absent_before_nested_name!(); // expected-error {{no type named 'G' in 'ns::Outer'}}
  (void)type_scope_absent_after_name!(); // expected-error {{no type named 'G' in 'ns::Outer::Mid'}}
  type_scope_absent_in_alias!(); // expected-error {{no type named 'G' in 'ns::S'}}
  type_scope_absent_in_parameter!(); // expected-error {{no type named 'G' in 'ns::S'}}
  type_scope_absent_in_catch!(); // expected-error {{no type named 'G' in 'ns::S'}}
}

// ---------------------------------------------------------------------------
// The name of a class, looked up in the class, is its constructor and not a
// type: `ns::S::S` does not name a type either.

namespace ns {
struct Derived : S {};
} // namespace ns

struct Plain {
  int p;
};

struct DerivedOfS : ns::S {};

template <class T>
macro constructor_name_in_class(T &&value) {
  return ^^{ static_cast<ns::S::\(type_of(value))*>(nullptr) };
}

template <class T>
macro constructor_name_in_plain_class(T &&value) {
  return ^^{ static_cast<Plain::\(type_of(value))*>(nullptr) };
}

template <class T>
macro constructor_name_in_derived_class(T &&value) {
  return ^^{ static_cast<DerivedOfS::\(type_of(value))*>(nullptr) };
}

template <class T>
macro constructor_name_of_base_in_derived_class(T &&value) {
  return ^^{ static_cast<ns::Derived::\(type_of(value))*>(nullptr) };
}

template <class T>
macro constructor_name_after_typename(T &&value) {
  return ^^{ static_cast<typename ns::S::\(type_of(value))*>(nullptr) };
}

void constructor_name_of_the_class(ns::S p) {
  (void)constructor_name_in_class!(p); // expected-error {{qualified reference to 'S' is a constructor name rather than a type in this context}}
}

void constructor_name_of_plain_class(Plain p) {
  (void)constructor_name_in_plain_class!(p); // expected-error {{qualified reference to 'Plain' is a constructor name rather than a type in this context}}
}

void constructor_name_of_derived_class(DerivedOfS p) {
  (void)constructor_name_in_derived_class!(p); // expected-error {{qualified reference to 'DerivedOfS' is a constructor name rather than a type in this context}}
}

// The injected-class-name of the base is a type in the derived class.
void name_of_the_base_class(ns::S p) {
  static_assert(std::is_same_v<decltype(constructor_name_of_base_in_derived_class!(p)), ns::S *>);
  static_assert(std::is_same_v<decltype(constructor_name_in_derived_class!(p)), ns::S *>);
}

// As for `typename ns::S::S`, only a warning.
void constructor_name_after_typename_keyword(ns::S p) {
  (void)constructor_name_after_typename!(p); // expected-warning {{ISO C++ specifies that qualified reference to 'S' is a constructor name rather than a type in this context, despite preceding 'typename' keyword}}
}

// ---------------------------------------------------------------------------
// A scope that depends on a template parameter: a macro that names the
// parameter of the template it is invoked in expands when that template is
// defined, with the type already fixed, so the scope cannot be looked up at an
// instantiation and the combination is diagnosed.

template <class T>
macro dependent_scope(T &&value) {
  return ^^{ static_cast<typename U::\(type_of(value))*>(nullptr) };
}

template <class U>
void dependent_scope_in_function_template(ns::S p) {
  (void)dependent_scope!(p); // expected-error {{the spliced type 'ns::S' cannot follow a scope that depends on a template parameter}}
}

template <class U>
struct DependentScopeInClassTemplate {
  void member(ns::S p) {
    (void)dependent_scope!(p); // expected-error {{the spliced type 'ns::S' cannot follow a scope that depends on a template parameter}}
  }
};
