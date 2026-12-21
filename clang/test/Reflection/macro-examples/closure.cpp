// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID %s

// closure! (cxx26/examples/macros/include/closure.h): the shape of each
// expansion, the located diagnostics, the recovery after an error and
// completion inside a closure body.

#include <closure.h>

#include <memory>
#include <string>
#include <utility>

#if defined(CASE_DIAG)

auto no_bar = closure!(x > 1); // expected-error {{a closure starts with '|' or '||'}}
auto no_body = closure!(|x|); // expected-error {{a closure needs a body}}
auto unclosed = closure!(|x, y x); // expected-error {{the parameter list is not closed by '|'}}
auto no_block = closure!(|x| -> int x); // expected-error {{a closure with a return type has a block body}}
auto no_type = closure!(|x: | x); // expected-error {{a type must follow ':'}}
auto bad_typed = closure!(|a b: int| a); // expected-error {{a typed parameter is `name: Type`}}
auto number = closure!(|1| 2); // expected-error {{a parameter is a name, `_`, `name: Type` or a C++ declaration}}
auto empty_param = closure!(|x, | x); // expected-error {{empty parameter}}

// After an error the code that calls the closure still parses: the recovery
// is a lambda of any arity.
auto after = closure!(|x| ); // expected-error {{a closure needs a body}}
void use() { after(1, 2, 3); }

#elif defined(CASE_VALID)

// Outside a function a lambda cannot have a capture-default, so the closure has
// no captures there: the macro asks where it is invoked
// (std::meta::current_function() in its body is the function around it).
constexpr auto at_namespace = closure!(|x| x > 1);
static_assert(at_namespace(2) && !at_namespace(1));
static_assert(closure!(|a, b| a + b)(2, 3) == 5);
// `move` is `[=]` in a function and `[]` here; it stays mutable.
auto moved_at_namespace = closure!(move |x| x + 1);
static_assert(__is_same(decltype(moved_at_namespace(1)), int));
// The capture list written out still works, in both places.
constexpr auto explicit_empty = closure!([] |x| x > 1);
static_assert(explicit_empty(2) && !explicit_empty(1));
constexpr bool explicit_in_function() {
  int n = 1;
  return closure!([n] |x| x + n)(1) == 2;
}
static_assert(explicit_in_function());

// A template argument, a static data member, a default member initializer and
// a default argument are not in a function either.
template <auto F> struct holder {
  static constexpr bool value = F(2);
};
static_assert(holder<closure!(|x| x > 1)>::value);
struct member_closures {
  static constexpr auto pred = closure!(|x| x > 1);
  bool (*apply)(int) = closure!(|x: int| x > 1);
};
static_assert(member_closures::pred(2));
constexpr bool through_default(int v, bool (*f)(int) = closure!(|x: int| x > 1)) { return f(v); }
static_assert(through_default(2) && !through_default(1));
inline namespace inner {
constexpr auto in_inner_namespace = closure!(|x| x * 2);
static_assert(in_inner_namespace(4) == 8);
}
// A closure in the body of a closure is in a function, even when the outer one
// is at namespace scope: it captures by reference.
constexpr auto nested_at_namespace = closure!(|x| closure!(|y| x + y));
static_assert(nested_at_namespace(3)(4) == 7);
// In a function the default is [&], also in a lambda and a member function.
struct member_function {
  constexpr int by_ref() {
    int n = 1;
    closure!(|| ++n)();
    return n;
  }
};
static_assert(member_function{}.by_ref() == 2);

constexpr bool expressions() {
  // The expression is returned; a parameter without a type is auto&&.
  static_assert(closure!(|x| x > 1)(2));
  static_assert(!closure!(|x| x > 1)(1));
  static_assert(closure!(|a, b| a + b)(2, 3) == 5);
  static_assert(closure!(|| 42)() == 42);
  static_assert(closure!(|_| 7)("ignored") == 7);

  // Typed parameters, in Rust's order or as C++ declarations; a return type.
  static_assert(closure!(|x: int, y: int| x * y)(6, 7) == 42);
  static_assert(closure!(|const std::string& s| s.size())(std::string("abc")) == 3);
  static_assert(__is_same(decltype(closure!(|x| -> long { return x; })(1)), long));

  // A block body is kept as written; closures nest.
  static_assert(closure!(|x| { int y = x; return y + 1; })(1) == 2);
  static_assert(closure!(|x| closure!(|y| x + y))(3)(4) == 7);
  return true;
}
static_assert(expressions());

// Captures: by reference by default, a copy for move, a list as written.
constexpr int by_ref() {
  int n = 1;
  auto bump = closure!(|| ++n);
  bump();
  return n;
}
static_assert(by_ref() == 2);

constexpr int by_copy() {
  int n = 1;
  auto bump = closure!(move || ++n);
  bump();
  return n;
}
static_assert(by_copy() == 1);

constexpr int by_list() {
  auto p = std::make_unique<int>(5);
  auto get = closure!([q = std::move(p)] |x| *q + x);
  return get(1);
}
static_assert(by_list() == 6);

#endif
