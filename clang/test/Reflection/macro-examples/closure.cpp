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

// Where a lambda cannot have a capture-default (namespace scope, class scope, a
// default argument, a template argument) the closure has no captures: the macro
// asks where it is invoked, std::meta::__x::__lambda_may_capture() (not
// std::meta::current_function(), which throws in a consteval block although
// the body of one is a block scope).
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

// A template argument, a static data member and a default argument are not in
// a function either (a default member initializer is a place where a lambda may
// capture, below).
template <auto F> struct holder {
  static constexpr bool value = F(2);
};
static_assert(holder<closure!(|x| x > 1)>::value);
struct member_closures {
  static constexpr auto pred = closure!(|x| x > 1);
  // A lambda with a capture-default is not convertible to a function pointer
  // even if it captures nothing, and a default member initializer allows one:
  // the empty capture list is written.
  bool (*apply)(int) = closure!([] |x: int| x > 1);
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

// A consteval block's body is a block scope, at namespace scope and in a class:
// a closure captures by reference there although current_function() throws.
consteval {
  int n = 1;
  auto add = closure!(|x| x + n);
  auto bump = closure!(|| ++n);
  bump();
  if (add(1) != 3 || n != 2)
    throw 0;
  // A lambda inside the block is a function of its own.
  auto inner = [] {
    int m = 5;
    return closure!(|x| x * m)(2);
  };
  if (inner() != 10)
    throw 0;
  // `move` copies, and the closure may change its copy.
  int c = 1;
  auto counter = closure!(move |x| { c += x; return c; });
  if (counter(1) != 2 || counter(1) != 3 || c != 1)
    throw 0;
  // A nested closure and an explicit capture list.
  if (closure!(|x| closure!(|y| x + y + n))(1)(2) != 5 || closure!([n] |x| x + n)(1) != 3)
    throw 0;
}
struct consteval_block_in_class {
  consteval {
    int n = 1;
    auto add = closure!(|x| x + n);
    if (add(1) != 2)
      throw 0;
  }
};
template <class T>
struct consteval_block_in_class_template {
  consteval {
    T n = 1;
    if (closure!(|x| x + n)(T(1)) != T(2))
      throw 0;
  }
};
template struct consteval_block_in_class_template<int>;
inline namespace in_consteval_block {
consteval {
  int n = 4;
  if (closure!(|x| x * n)(2) != 8)
    throw 0;
}
}
void consteval_block_in_function() {
  consteval {
    int n = 1;
    if (closure!(|x| x + n)(1) != 2)
      throw 0;
  }
}

// A default member initializer may capture (it can use `this`): the closure
// is [&], also in a local class and a class template, and the member is
// reachable through it.
struct default_member_initializer {
  int base = 3;
  int sum = closure!(|x| x + base)(1);
  int product{closure!(|x| x * base)(2)};
  int by_lambda = [this] { return closure!(|x| x + base)(2); }();
};
static_assert(default_member_initializer{}.sum == 4);
static_assert(default_member_initializer{}.product == 6);
static_assert(default_member_initializer{}.by_lambda == 5);
template <class T>
struct default_member_initializer_in_template {
  T base = 3;
  T sum = closure!(|x| x + base)(T(1));
};
static_assert(default_member_initializer_in_template<long>{}.sum == 4);
constexpr bool local_class_member_initializer() {
  struct local {
    int base = 2;
    int sum = closure!(|x| x + base)(1);
  };
  return local{}.sum == 3;
}
static_assert(local_class_member_initializer());

// Constructors, member functions and lambdas in a function template.
struct in_constructor {
  int v;
  constexpr in_constructor(int n) : v(closure!(|x| x + n)(1)) {}
};
static_assert(in_constructor(2).v == 3);
template <class T>
constexpr T in_function_template(T t) {
  return closure!(|x| x + t)(t);
}
static_assert(in_function_template(2) == 4);
constexpr int in_lambda() {
  int n = 1;
  return [&] { int m = 2; return closure!(|x| x + n + m)(1); }();
}
static_assert(in_lambda() == 4);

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
