// RUN: %clang -std=c++29 -x objective-c++ -fobjc-runtime=gnustep-2.0 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s
// expected-no-diagnostics

// The type of a variable that is declared with an Objective-C object pointer
// type reaches a cast that a macro writes as a plain type name that carries no
// source information. The filler of the type location of an object pointer
// type or of an object type read the type source information of the type
// specifier unconditionally and dereferenced a null pointer.
//
// The crash names its visitor only, so each form is in its own function:
// comment out the others to find the one that regresses.

#include <meta>
#include <type_traits>

@protocol Pr
@end
@interface Foo
@end
@interface Bar <Pr>
@end

template <class T>
macro my_fwd(T &&value) {
  return ^^{ static_cast<\(type_of(value))&&>(\(value)) };
}

#define SAME_AS_DIRECT(p)                                                      \
  static_assert(std::is_same_v<decltype(my_fwd!(p)),                           \
                               decltype(static_cast<decltype(p) &&>(p))>)

void interface_pointer(Foo *p) { SAME_AS_DIRECT(p); }
void interface_pointer_to_pointer(Foo **p) { SAME_AS_DIRECT(p); }
void const_interface_pointer(Foo *const p) { SAME_AS_DIRECT(p); }
void id_pointer(id p) { SAME_AS_DIRECT(p); }
void id_with_protocol(id<Pr> p) { SAME_AS_DIRECT(p); }
void class_pointer(Class p) { SAME_AS_DIRECT(p); }
void interface_with_protocol(Bar<Pr> *p) { SAME_AS_DIRECT(p); }
void interface_with_protocol_pointer(Bar<Pr> **p) { SAME_AS_DIRECT(p); }
void typedef_of_interface_pointer(void) {
  typedef Foo *FooPointer;
  FooPointer p = 0;
  SAME_AS_DIRECT(p);
}

// The object type below an object pointer is an object type location of its
// own.
template <class T>
macro my_deref(T &&value) {
  return ^^{ static_cast<\(std::meta::remove_pointer(type_of(value)))&>(*\(value)) };
}
void object_type(Bar<Pr> *p) { (void)my_deref!(p); }

// A declaration that a macro writes with the spliced type reaches the same
// filler.
template <class T>
macro my_copy(T &&value) {
  return ^^{ \(type_of(value)) copy = \(value); };
}
void declaration(Foo *p) { my_copy!(p); }

// The forms that did not crash before keep working.
void selector(SEL p) { SAME_AS_DIRECT(p); }
void integer(int p) { SAME_AS_DIRECT(p); }
