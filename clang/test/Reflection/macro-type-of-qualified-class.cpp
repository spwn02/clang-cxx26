// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// The type of a variable that is declared with a qualified class name keeps the
// qualifier it was written with. A macro that splices that type back into a
// cast writes no scope, and the location of the class type used to be built
// from the (empty) scope, which asserted in TagTypeLoc::setQualifierLoc. A
// reflection of the type itself (`^^ns::S`) has no qualifier and always worked.
//
// The assertion names no function, so each form is in its own function: comment
// out the others to find the one that regresses.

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
} // namespace ns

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
