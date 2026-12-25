// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -fms-extensions -Wno-ignored-attributes -Xclang -verify %s
// expected-no-diagnostics

// The type of a variable that is declared with a type attribute, such as a
// nullability qualifier, keeps an AttributedType. A macro that splices that
// type back into a cast receives it as a plain type name that carries no
// source information, so no attribute was written for the AttributedType and
// the filler of its type location found no Attr* for it and aborted in
// TypeProcessingState::takeAttrForAttributedType. The location of such a type
// has no Attr*, as the one of a type that was never written does.
//
// The abort names no function, so each family is in its own function: comment
// out the others to find the one that regresses.

#include <meta>
#include <type_traits>

template <class T>
macro my_fwd(T &&value) {
  return ^^{ static_cast<\(type_of(value))&&>(\(value)) };
}

#define SAME_AS_DIRECT(p)                                                      \
  static_assert(std::is_same_v<decltype(my_fwd!(p)),                           \
                               decltype(static_cast<decltype(p) &&>(p))>)

void nonnull(int *_Nonnull p) { SAME_AS_DIRECT(p); }
void nullable(int *_Nullable p) { SAME_AS_DIRECT(p); }
void null_unspecified(int *_Null_unspecified p) { SAME_AS_DIRECT(p); }
void nullable_pointer_to_pointer(int *_Nullable *p) { SAME_AS_DIRECT(p); }
void nullable_inner(int *_Nonnull *_Nullable p) { SAME_AS_DIRECT(p); }

#define NONNULL _Nonnull
void nullability_through_a_macro(int *NONNULL p) { SAME_AS_DIRECT(p); }

void address_space(int __attribute__((address_space(1))) * p) {
  SAME_AS_DIRECT(p);
}
void address_space_pointer(int __attribute__((address_space(1))) * *p) {
  SAME_AS_DIRECT(p);
}

void annotate_type(int *[[clang::annotate_type("x")]] p) { SAME_AS_DIRECT(p); }

void vectorcall(void(__attribute__((vectorcall)) * p)(int)) {
  SAME_AS_DIRECT(p);
}
void ms_abi(void(__attribute__((ms_abi)) * p)(int)) { SAME_AS_DIRECT(p); }
void regcall(void(__attribute__((regcall)) * p)(int)) { SAME_AS_DIRECT(p); }
void stdcall(void(__attribute__((stdcall)) * p)(int)) { SAME_AS_DIRECT(p); }
void preserve_most(void(__attribute__((preserve_most)) * p)(int)) {
  SAME_AS_DIRECT(p);
}
void preserve_none(void(__attribute__((preserve_none)) * p)(int)) {
  SAME_AS_DIRECT(p);
}
void swiftcall(void(__attribute__((swiftcall)) * p)(int)) {
  SAME_AS_DIRECT(p);
}

void ptr32(int *__ptr32 p) { SAME_AS_DIRECT(p); }
void ptr64(int *__ptr64 p) { SAME_AS_DIRECT(p); }
void sptr(int *__sptr p) { SAME_AS_DIRECT(p); }
void uptr(int *__uptr p) { SAME_AS_DIRECT(p); }

void noderef(int __attribute__((noderef)) * p) { SAME_AS_DIRECT(p); }

// A declaration that a macro writes with the spliced type reaches the same
// filler, and so does a member that a class injection declares.
template <class T>
macro my_copy(T &&value) {
  return ^^{ \(type_of(value)) copy = \(value); };
}

void declaration(int *_Nonnull p) { my_copy!(p); }

// The forms that did not abort before keep working.
void unattributed(int *p) { SAME_AS_DIRECT(p); }
void const_pointer(int *const p) { SAME_AS_DIRECT(p); }
