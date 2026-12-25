// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s
// expected-no-diagnostics

// A macro that splices the type of a variable back into a cast receives the
// type as a plain type name that carries no source information. When the type
// of the variable is spelled with decltype, __typeof__, a transform trait or a
// pack index, the filler of its type location asserted the kind of the type
// specifier it expected and found a type name instead.
//
// The assertion names its visitor only, so each form is in its own function:
// comment out the others to find the one that regresses.

#include <meta>
#include <type_traits>

namespace ns {
struct S {
  int x;
};
enum F : short { f0 };
} // namespace ns

template <class T>
macro my_fwd(T &&value) {
  return ^^{ static_cast<\(type_of(value))&&>(\(value)) };
}

void decltype_pointer(decltype(ns::S{}) *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S *&&>);
}

void decltype_pointer_to_pointer(decltype(ns::S{}) **p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S **&&>);
}

void decltype_value(decltype(ns::S{}) p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S &&>);
}

void transform_trait_value(std::remove_cvref_t<const ns::S &> p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S &&>);
}

void underlying_type_pointer(__underlying_type(ns::F) *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), short *&&>);
}

void underlying_type_value(__underlying_type(ns::F) p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), short &&>);
}

void typeof_expression_value(__typeof__(ns::S{}) p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S &&>);
}

void typeof_expression_pointer(__typeof__(ns::S{}) *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S *&&>);
}

void typeof_type_pointer(__typeof__(ns::S) *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), ns::S *&&>);
}

template <class... Ts>
void pack_index_pointer(Ts...[0] *p) {
  static_assert(std::is_same_v<decltype(my_fwd!(p)), int *&&>);
}
void use_pack_index_pointer(int i) { pack_index_pointer<int, long>(&i); }

// The forms that did not assert before keep working.
void decltype_auto_variable() {
  decltype(auto) x = ns::S{};
  static_assert(std::is_same_v<decltype(my_fwd!(x)), ns::S &&>);
}

void auto_pointer(ns::S *p) {
  auto *q = p;
  static_assert(std::is_same_v<decltype(my_fwd!(q)), ns::S *&&>);
}
