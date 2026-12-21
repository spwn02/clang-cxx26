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

// At namespace scope the capture list is written: a lambda there cannot have
// the default [&].
constexpr auto at_namespace = closure!([] |x| x > 1);
static_assert(at_namespace(2) && !at_namespace(1));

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
