// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// The type of a variable that is declared with a qualified class name keeps the
// qualifier it was written with. A macro that splices that type back into a
// cast writes no scope, and the location of the class type used to be built
// from the (empty) scope, which asserted in TagTypeLoc::setQualifierLoc. A
// reflection of the type itself (`^^ns::S`) has no qualifier and always worked.
//
// The same holds for a typedef or alias, and for a name that a using-declaration
// brought in, once it is below a pointer: only the outermost alias is removed
// from the type of the variable, so the qualified alias reaches the cast and
// asserted in the location of its type as well.
//
// The assertion names no function, so each form is in its own function: comment
// out the others to find the one that regresses.

#include <cstddef>
#include <meta>
#include <type_traits>

namespace ns {
struct S {
  int x;
};
union U {
  int i;
};
enum E { e0 };
enum class EC { a };
namespace inner {
struct N {
  int n;
};
} // namespace inner
using Alias = S;
typedef S TD;
template <class T>
struct B {
  using type = T;
};
} // namespace ns

namespace imported {
using ns::S;
using ns::Alias;
} // namespace imported

struct G {
  int g;
};

using ns::S;

template <class T>
macro my_fwd(T &&value) {
  return ^^{ static_cast<\(type_of(value))&&>(\(value)) };
}

void qualified_struct(ns::S p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S &&>);
}

void qualified_const_struct(const ns::S p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), const ns::S &&>);
}

void qualified_struct_pointer(ns::S *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S *&&>);
}

void qualified_struct_with_keyword(struct ns::S p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S &&>);
}

void qualified_struct_through_using_declaration(S p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S &&>);
}

void qualified_union(ns::U p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::U &&>);
}

void qualified_enum(ns::E p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::E &&>);
}

void qualified_scoped_enum(ns::EC p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::EC &&>);
}

void doubly_qualified_struct(ns::inner::N p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::inner::N &&>);
}

void qualified_struct_local_variable() {
  ns::S local{};
  static_assert(std::is_same_v<decltype(my_fwd!(local)), ns::S &&>);
}

// An alias or a using-declaration of a qualified name, below a pointer.
void alias_pointer(ns::Alias *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S *&&>);
}

void typedef_pointer(ns::TD *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S *&&>);
}

void const_alias_pointer(const ns::Alias *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), const ns::S *&&>);
}

void alias_pointer_to_pointer(ns::Alias **p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S **&&>);
}

void using_declared_struct_pointer(imported::S *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S *&&>);
}

void using_declared_alias_pointer(imported::Alias *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S *&&>);
}

void member_typedef_pointer(ns::B<int>::type *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), int *&&>);
}

void standard_size_pointer(std::size_t *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), std::size_t *&&>);
}

void alias_local_variable() {
  ns::Alias *local = nullptr;
  static_assert(std::is_same_v<decltype(my_fwd!(local)), ns::S *&&>);
}

// A scope that is written in front of the spliced type is looked up like the
// name of the type written after it; macro-scope-before-spliced-type.cpp has
// the forms. It used to be dropped without a diagnostic, for any type. Here the
// type has no such name in the scope, or no name at all.
template <class T>
macro my_scoped(T &&value) {
  return ^^{ static_cast<ns::\(type_of(value))&&>(\(value)) };
}

void scope_in_front_of_unqualified_struct(G p) {
  (void)my_scoped!(p); // expected-error {{no type named 'G' in namespace 'ns'}}
}

void scope_in_front_of_int(int p) {
  (void)my_scoped!(p); // expected-error {{the spliced type 'int' cannot follow a scope: it is not a plain type name that can be looked up in namespace 'ns'}}
}

// The scope names the class: it means the spliced type.
void scope_in_front_of_qualified_struct(ns::S p) {
  static_assert(std::is_same_v<decltype(my_scoped!(p)), ns::S &&>);
}

void scope_in_front_of_alias_of_struct(ns::Alias p) {
  static_assert(std::is_same_v<decltype(my_scoped!(p)), ns::S &&>);
}

// The forms that did not assert before keep working.
void unqualified_struct(G p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), G &&>);
}

void qualified_struct_reference(ns::S &p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S &>);
}

void alias_of_struct(ns::Alias p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S &&>);
}

void int_parameter(int p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), int &&>);
}

// The state an editor passes through while a constructor is typed. The
// parameter that is being declared has the same name as the template parameter
// pack, so the recovery resolves the misspelled `args` in the initializer to it,
// and its qualified class type reaches the macro.
template <class T>
struct Holder {
  template <class... Args> // expected-note {{template parameter is declared here}}
  explicit Holder(ns::S Args &&...args) // expected-error {{declaration of 'Args' shadows template parameter}} expected-error {{expected ')'}} expected-note {{to match this '('}} expected-note {{'Args' declared here}}
      : value(my_fwd!(args)...) { // expected-error {{use of undeclared identifier 'args'; did you mean 'Args'?}} expected-error {{pack expansion does not contain any unexpanded parameter packs}}
  }

  T value;
};

// The same state with the parameter being a pointer to an alias.
template <class T>
struct HolderOfAlias {
  template <class... Args> // expected-note {{template parameter is declared here}}
  explicit HolderOfAlias(ns::Alias *Args &&...args) // expected-error {{declaration of 'Args' shadows template parameter}} expected-error {{expected ')'}} expected-note {{to match this '('}} expected-note {{'Args' declared here}}
      : value(my_fwd!(args)...) { // expected-error {{use of undeclared identifier 'args'; did you mean 'Args'?}} expected-error {{pack expansion does not contain any unexpanded parameter packs}}
  }

  T value;
};
