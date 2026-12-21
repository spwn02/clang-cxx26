// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-role -Xclang -code-completion-at=%s:265:58 %s -o - 2>&1 | FileCheck %s --check-prefix=COMPLETE-FUNCTION
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-role -Xclang -code-completion-at=%s:266:60 %s -o - 2>&1 | FileCheck %s --check-prefix=COMPLETE-NAMESPACE
// expected-no-diagnostics

// A macro expands at its invocation, so inside the body of a macro (and in the
// consteval helpers it calls) std::meta::current_function(), current_class()
// and current_namespace() describe the invocation point: the function (or
// lambda call operator) around `name!(...)`, its class, its namespace. Where
// the invocation has no function or class, they fail as they do at that
// place outside a macro. Evaluation outside a macro body is unchanged, and
// so is the library's own use of these queries (members_of reports the
// origin of its exceptions with current_function()).

#include <__meta/token_locations.h>
#include <meta>

#include <cstddef>

namespace sm = std::meta;
using sm::info;

struct Pair {
  int a;
  int b;
};

// Not macros: a consteval helper keeps its own meaning outside a macro body.
consteval info own_function() { return sm::current_function(); }
static_assert(own_function() == ^^own_function);

// What a macro body can ask, as helpers: they also see the invocation point.
consteval info function_or_null() {
  try {
    return sm::current_function();
  } catch (const sm::exception &) {
    return info{};
  }
}
consteval info class_or_null() {
  try {
    return sm::current_class();
  } catch (const sm::exception &) {
    return info{};
  }
}

// The answers, as constants of type std::meta::info.
__macro fn() { return ^^{ \(sm::reflect_constant(function_or_null())) }; }
__macro cls() { return ^^{ \(sm::reflect_constant(class_or_null())) }; }
__macro ns() { return ^^{ \(sm::reflect_constant(sm::current_namespace())) }; }

// The queries called in the macro body itself, not through a helper.
__macro direct_fn() {
  try {
    return ^^{ \(sm::reflect_constant(sm::current_function())) };
  } catch (const sm::exception &) {
    return ^^{ \(sm::reflect_constant(info{})) };
  }
}
__macro direct_cls() {
  try {
    return ^^{ \(sm::reflect_constant(sm::current_class())) };
  } catch (const sm::exception &) {
    return ^^{ \(sm::reflect_constant(info{})) };
  }
}

// For an invocation in a template: waits for the instantiation.
__macro fn_at_instantiation() {
  (void)sm::expand_at_instantiation();
  return ^^{ \(sm::reflect_constant(function_or_null())) };
}
__macro cls_at_instantiation() {
  (void)sm::expand_at_instantiation();
  return ^^{ \(sm::reflect_constant(class_or_null())) };
}

// The library asks current_function() for itself, to name the origin of the
// exception it may throw: that stays the library function wherever the
// macro is invoked, also where there is no function.
__macro pair_members() {
  std::size_t n = 0;
  for (info m : sm::members_of(^^Pair, sm::access_context::unchecked()))
    if (sm::is_nonstatic_data_member(m))
      ++n;
  return ^^{ \(sm::reflect_constant(n)) };
}

// A declaration macro names the three answers.
__macro declare_scope(sm::token_sequence name) {
  return ^^{
    static constexpr info \(name)[3] = {
        \(sm::reflect_constant(function_or_null())),
        \(sm::reflect_constant(class_or_null())),
        \(sm::reflect_constant(sm::current_namespace()))};
  };
}

__macro identity(auto &&x) { return ^^{ \(x) }; }
__macro nested() { return ^^{ fn!() }; }

// The context the macro is invoked in is the one asked about: a free
// function.
namespace N {
void free_function() {
  static_assert(fn!() == ^^free_function);
  static_assert(direct_fn!() == ^^free_function);
  static_assert(fn!() == sm::current_function());
  static_assert(cls!() == info{});
  static_assert(direct_cls!() == info{});
  static_assert(ns!() == ^^N);
  static_assert(ns!() == sm::current_namespace());
  static_assert(pair_members!() == 2);

  // Where the macro is invoked in a block, not where it is defined.
  {
    static_assert(fn!() == ^^free_function);
  }
  declare_scope!(scope);
  static_assert(scope[0] == ^^free_function);
  static_assert(scope[1] == info{});
  static_assert(scope[2] == ^^N);
}

// A macro invoked in the arguments of a macro, and in the expansion of one.
void nesting() {
  static_assert(identity!(fn!()) == ^^nesting);
  static_assert(identity!(identity!(direct_fn!())) == ^^nesting);
  static_assert(nested!() == ^^nesting);
  static_assert(identity!(nested!()) == ^^nesting);
}

// A member function: the function, its class, the class's namespace.
struct S {
  void member() {
    static_assert(fn!() == ^^member);
    static_assert(direct_fn!() == ^^member);
    static_assert(fn!() == sm::current_function());
    static_assert(cls!() == ^^S);
    static_assert(direct_cls!() == ^^S);
    static_assert(cls!() == sm::current_class());
    static_assert(ns!() == ^^N);
    declare_scope!(scope);
    static_assert(scope[0] == ^^member);
    static_assert(scope[1] == ^^S);
    static_assert(scope[2] == ^^N);
  }

  static constexpr int member_static() {
    static_assert(fn!() == ^^member_static);
    return 0;
  }

  // In the class itself there is a class and no function; a declaration
  // macro there, and an initializer.
  static constexpr info at_class_fn = fn!();
  static constexpr info at_class_cls = cls!();
  static constexpr info at_class_cls_direct = direct_cls!();
  static constexpr info at_class_ns = ns!();
  static constexpr info at_class_members = pair_members!() == 2 ? ^^S : info{};
  declare_scope!(class_scope);
  int in_initializer = (fn!() == info{}) ? 1 : 2;
};
static_assert(S::at_class_fn == info{});
static_assert(S::at_class_cls == ^^S);
static_assert(S::at_class_cls_direct == ^^S);
static_assert(S::at_class_ns == ^^N);
static_assert(S::at_class_members == ^^S);
static_assert(S::class_scope[0] == info{});
static_assert(S::class_scope[1] == ^^S);
static_assert(S::class_scope[2] == ^^N);
static_assert(S{}.in_initializer == 1);

// A lambda is a function of its own, as it is outside a macro.
void with_lambda() {
  auto l = [] {
    static_assert(fn!() == sm::current_function());
    static_assert(fn!() != ^^with_lambda);
    static_assert(sm::is_function(fn!()));
    static_assert(sm::is_function(direct_fn!()));
    static_assert(direct_fn!() == fn!());
    static_assert(ns!() == ^^N);
    return 1;
  };
  (void)l;
  static_assert(fn!() == ^^with_lambda);
}

// Namespace scope: there is no function, nor a class; the namespace is the
// one enclosing the invocation.
constexpr info at_namespace_fn = fn!();
constexpr info at_namespace_direct = direct_fn!();
constexpr info at_namespace_cls = cls!();
constexpr info at_namespace_ns = ns!();
constexpr std::size_t at_namespace_members = pair_members!();
declare_scope!(namespace_scope);

namespace Inner {
constexpr info inner_ns = ns!();
declare_scope!(inner_scope);
} // namespace Inner
} // namespace N

static_assert(N::at_namespace_fn == info{});
static_assert(N::at_namespace_direct == info{});
static_assert(N::at_namespace_cls == info{});
static_assert(N::at_namespace_ns == ^^N);
static_assert(N::at_namespace_members == 2);
static_assert(N::namespace_scope[0] == info{});
static_assert(N::namespace_scope[1] == info{});
static_assert(N::namespace_scope[2] == ^^N);
static_assert(N::Inner::inner_ns == ^^N::Inner);
static_assert(N::Inner::inner_scope[2] == ^^N::Inner);

// The global namespace.
constexpr info global_ns = ns!();
static_assert(global_ns == ^^::);
constexpr info global_fn = fn!();
static_assert(global_fn == info{});

// A function template: the macro is expanded for the specialization when it
// waits for the instantiation; a lambda inside it is that lambda.
template <class T>
void function_template() {
  static_assert(fn_at_instantiation!() == sm::current_function());
  static_assert(fn_at_instantiation!() == ^^function_template<T>);
  static_assert(cls_at_instantiation!() == info{});
  static_assert(identity!(fn_at_instantiation!()) == ^^function_template<T>);
}
template void function_template<int>();
template void function_template<char>();

template <class T>
struct ClassTemplate {
  void member() {
    static_assert(fn_at_instantiation!() == sm::current_function());
    static_assert(cls_at_instantiation!() == ^^ClassTemplate<T>);
    static_assert(cls_at_instantiation!() == sm::current_class());
  }
  static constexpr info in_class = cls_at_instantiation!();
};
template struct ClassTemplate<int>;
static_assert(ClassTemplate<int>::in_class == ^^ClassTemplate<int>);
static_assert(ClassTemplate<long>::in_class == ^^ClassTemplate<long>);

// Outside a macro nothing changed: the call is where it is written.
consteval info outer() {
  info in_helper = own_function();
  return in_helper == ^^own_function ? sm::current_function() : info{};
}
static_assert(outer() == ^^outer);

// A macro asked to complete inside its arguments sees the scope of the
// invocation as well.
namespace mx = std::meta::__x;
__macro complete_scope(sm::token_sequence ts) {
  if (mx::__is_completion(ts[0])) {
    const bool in_function = function_or_null() != info{};
    (void)mx::__complete(ts[0], in_function ? "in_function" : "at_namespace",
                         "insert", mx::__completion_kind::property);
  }
  return ^^{ 0 };
}
void completion_in_function() { (void)complete_scope!(hx_); }
constexpr int completion_at_namespace = complete_scope!(hx_);
// COMPLETE-FUNCTION: remark: macro completion kind=2 label=in_function
// COMPLETE-NAMESPACE: remark: macro completion kind=2 label=at_namespace
