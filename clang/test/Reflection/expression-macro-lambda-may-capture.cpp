// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -DPLAIN -ferror-limit=0 -Xclang -verify=plain %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-role -Xclang -code-completion-at=%s:393:60 %s -o - 2>&1 | FileCheck %s --check-prefix=COMPLETE-FUNCTION
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-role -Xclang -code-completion-at=%s:394:62 %s -o - 2>&1 | FileCheck %s --check-prefix=COMPLETE-NAMESPACE
// expected-no-diagnostics

// std::meta::__x::__lambda_may_capture() answers, in the body of an expression
// macro, whether a lambda-expression written where the macro is invoked may
// have a capture-default or a simple-capture: [expr.prim.lambda.capture], its
// innermost enclosing scope is a block scope or it is in a default member
// initializer. (A consteval block's body is a block scope although its
// evaluation point inhabits the enclosing scope, so std::meta::current_function()
// is no answer to this: it throws at namespace and class scope.)
//
// YES() expands to a lambda with a capture-default where the answer is true,
// and is an error where it is not: a wrong `true` is the compiler's "non-local
// lambda expression cannot have a capture-default" on the expansion, a wrong
// `false` is the macro's own error. NO() is the reverse and expands to a lambda
// without captures. The second run (-DPLAIN) writes `[&]` in every place, to
// show the compiler rejects it exactly in the places NO() stands (the lines
// that carry the error the run expects), so the expectations here are the
// compiler's.

#include <__meta/token_locations.h>
#include <meta>

#include <coroutine>
#include <debugging>

namespace sm = std::meta;
namespace mx = std::meta::__x;

__macro yes() {
  if (!mx::__lambda_may_capture())
    std::constexpr_error_str("lambda_may_capture", "a lambda may not capture here");
  return ^^{ [&] { return 1; }() };
}
__macro no() {
  if (mx::__lambda_may_capture())
    std::constexpr_error_str("lambda_may_capture", "a lambda may capture here");
  return ^^{ [] { return 0; }() };
}
// The answer as a constant.
__macro may() { return mx::__lambda_may_capture() ? ^^{ true } : ^^{ false }; }

__macro identity(auto &&x) { return ^^{ \(x) }; }
__macro nested_yes() { return ^^{ yes!() }; }
__macro nested_no() { return ^^{ no!() }; }
// Waits for the instantiation in a template; then answers there.
__macro yes_at_instantiation() {
  (void)sm::expand_at_instantiation();
  return ^^{ yes!() };
}
__macro no_at_instantiation() {
  (void)sm::expand_at_instantiation();
  return ^^{ no!() };
}

#ifdef PLAIN
#  define YES() ([&] { return 1; }())
#  define NO() ([&] { return 0; }())
#  define NESTED_YES() YES()
#  define NESTED_NO() NO()
#  define YES_AT_INSTANTIATION() YES()
#  define NO_AT_INSTANTIATION() NO()
#  define IDENTITY(x) x
#else
#  define YES() yes!()
#  define NO() no!()
#  define NESTED_YES() nested_yes!()
#  define NESTED_NO() nested_no!()
#  define YES_AT_INSTANTIATION() yes_at_instantiation!()
#  define NO_AT_INSTANTIATION() no_at_instantiation!()
#  define IDENTITY(x) identity!(x)
#endif

// ---------------------------------------------------------------------------
// A block scope: the body of a function, a member function, a constructor, a
// lambda, a coroutine, any compound statement.

void function_body() {
  (void)YES();
  { (void)YES(); }
  { { (void)YES(); } }
  if (YES()) {}
  for (int i = YES(); i < 0; ++i) { (void)YES(); }
  switch (YES()) { case 1: (void)YES(); break; default: break; }
  try { (void)YES(); } catch (...) { (void)YES(); }
  static int s = YES();
  constexpr int c = YES();
  static_assert(YES() == 1);
  if constexpr (YES() == 1) { (void)YES(); }
  (void)sizeof(YES());
  (void)IDENTITY(YES());
  (void)NESTED_YES();
  (void)IDENTITY(NESTED_YES());
  (void)s;
  (void)c;
}

struct Members {
  int v = 0;
  void member() { (void)YES(); }
  void const_member() const { (void)YES(); }
  static void static_member() { (void)YES(); }
  Members() : v(YES()) { (void)YES(); }
  Members(int) try : v(YES()) { (void)YES(); } catch (...) { (void)YES(); }
  ~Members() { (void)YES(); }
  Members &operator=(const Members &) { (void)YES(); return *this; }
  operator bool() const { return YES(); }
};

auto lambda_body() {
  auto l = [] { (void)YES(); return 1; };
  auto g = [](auto x) { (void)YES(); return x; };
  auto m = [] { return [] { return YES(); }; };
  return l() + g(1) + m()();
}

struct Task {
  struct promise_type {
    Task get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
Task coroutine_body() {
  (void)YES();
  co_await std::suspend_never{};
  (void)YES();
}

// A local class: its member functions are function bodies; its default member
// initializers are default member initializers; its default arguments are not.
void local_class() {
  struct Local {
    int m = YES();
    void f() { (void)YES(); }
    void g(int = NO()); // plain-error {{non-local lambda expression cannot have a capture-default}}
  };
  // Declared in the function, whose scope the lambda is in.
  void local_function(int = YES());
  (void)Local{};
}

// ---------------------------------------------------------------------------
// A consteval block: its body is a block scope at namespace scope, in a class
// and in a function, and std::meta::current_function() throws in the first two.

consteval {
  int n = 1;
  auto c = YES();
  (void)c;
  (void)n;
  static_assert(YES() == 1);
  { (void)YES(); }
}
consteval {
  auto l = [] { return YES(); };
  (void)l;
}
namespace in_a_namespace {
consteval { (void)YES(); }
inline namespace inner {
consteval { (void)YES(); }
}
}
struct ConstevalBlockInClass {
  consteval { (void)YES(); }
  consteval { int n = 1; (void)(YES() + n); }
};
template <class T>
struct ConstevalBlockInClassTemplate {
  consteval { (void)YES(); }
};
void consteval_block_in_function() {
  consteval { (void)YES(); }
}

// ---------------------------------------------------------------------------
// A default member initializer is the one place outside a block scope where a
// lambda may capture (it can use `this`), also in a local class and in a class
// template, and at namespace scope when the class is.

struct DefaultMemberInitializers {
  int a = YES();
  int b{YES()};
  int c = (YES(), 2);
  int d = [] { return YES(); }();
  int e = IDENTITY(YES());
  int f = NESTED_YES();
  int h = may!() ? 1 : 0;
};
static_assert(DefaultMemberInitializers{}.h == 1);

template <class T>
struct DefaultMemberInitializersInATemplate {
  int a = YES();
  int b = YES_AT_INSTANTIATION();
  int c = may!() ? 1 : 0;
};
template struct DefaultMemberInitializersInATemplate<int>;
static_assert(DefaultMemberInitializersInATemplate<int>{}.c == 1);

// ---------------------------------------------------------------------------
// Not a block scope and not a default member initializer: no capture-default.

// Namespace scope.
constexpr int at_global = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
static_assert(!may!());
int global_variable = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
inline int inline_variable = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
extern "C++" { constexpr int in_linkage = NO(); } // plain-error {{non-local lambda expression cannot have a capture-default}}
namespace no_capture_namespace {
constexpr int at_namespace = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
inline namespace inner {
constexpr int at_inline_namespace = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
}
}
static_assert(NO() == 0); // plain-error {{non-local lambda expression cannot have a capture-default}}
constexpr int through_macro_argument = IDENTITY(NO()); // plain-error {{non-local lambda expression cannot have a capture-default}}
constexpr int through_expansion = NESTED_NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
constexpr int through_both = IDENTITY(NESTED_NO()); // plain-error {{non-local lambda expression cannot have a capture-default}}

// A declaration at namespace scope.
decltype(NO()) decltype_operand; // plain-error {{non-local lambda expression cannot have a capture-default}}
enum Enumeration { enumerator = NO() }; // plain-error {{non-local lambda expression cannot have a capture-default}}
enum class ScopedEnumeration : char { enumerator = NO() }; // plain-error {{non-local lambda expression cannot have a capture-default}}
alignas(NO() + 1) char aligned; // plain-error {{non-local lambda expression cannot have a capture-default}}
int array_bound[NO() + 1]; // plain-error {{non-local lambda expression cannot have a capture-default}}
using ArrayBound = int[NO() + 1]; // plain-error {{non-local lambda expression cannot have a capture-default}}

// A default argument, a noexcept-specifier, a trailing return type of a function
// that is not a member.
void default_argument(int = NO()); // plain-error {{non-local lambda expression cannot have a capture-default}}
constexpr int default_argument_defined(int v = NO()) { return v; } // plain-error {{non-local lambda expression cannot have a capture-default}}
static_assert(default_argument_defined() == 0);
void noexcept_specifier() noexcept(NO() == 0); // plain-error {{non-local lambda expression cannot have a capture-default}}
auto trailing_return() -> decltype(NO()); // plain-error {{non-local lambda expression cannot have a capture-default}}
void parameter_in_body(int p = NO()) { (void)p; } // plain-error {{non-local lambda expression cannot have a capture-default}}

// A template: its default arguments, a variable template's initializer, a
// concept, a requires-clause.
template <int N = NO()> struct DefaultTemplateArgument {}; // plain-error {{non-local lambda expression cannot have a capture-default}}
template <class T> constexpr int variable_template = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
template <class T> concept Concept = NO() == 0; // plain-error {{non-local lambda expression cannot have a capture-default}}
template <class T> requires (NO() == 0) void requires_clause() {} // plain-error {{non-local lambda expression cannot have a capture-default}}
template <class T> void trailing_requires() requires (NO() == 0) {} // plain-error {{non-local lambda expression cannot have a capture-default}}
template <class T> using AliasTemplate = int[NO() + 1]; // plain-error {{non-local lambda expression cannot have a capture-default}}
template <class T> void template_default_argument(int = NO()); // plain-error {{non-local lambda expression cannot have a capture-default}}
template <class T> void template_noexcept() noexcept(NO() == 0); // plain-error {{non-local lambda expression cannot have a capture-default}}
template <class T> constexpr int function_template_returning() { return YES(); }

// Class scope.
struct ClassScope {
  static constexpr int static_member = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
  static inline int static_inline = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
  template <class T> static constexpr int member_variable_template = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
  static_assert(NO() == 0); // plain-error {{non-local lambda expression cannot have a capture-default}}
  int array_member[NO() + 1]; // plain-error {{non-local lambda expression cannot have a capture-default}}
  int bit_field : NO() + 1; // plain-error {{non-local lambda expression cannot have a capture-default}}
  alignas(NO() + 1) char aligned_member; // plain-error {{non-local lambda expression cannot have a capture-default}}
  enum { enumerator = NO() }; // plain-error {{non-local lambda expression cannot have a capture-default}}
  using Array = int[NO() + 1]; // plain-error {{non-local lambda expression cannot have a capture-default}}
  void default_argument(int = NO()) {} // plain-error {{non-local lambda expression cannot have a capture-default}}
  ClassScope(int = NO()) {} // plain-error {{non-local lambda expression cannot have a capture-default}}
  friend void friend_function(int = NO()) {} // plain-error {{non-local lambda expression cannot have a capture-default}}
  template <class T> void template_default_argument(T = NO()) {} // plain-error {{non-local lambda expression cannot have a capture-default}}
  struct Nested {
    static constexpr int static_member = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
    void default_argument(int = NO()) {} // plain-error {{non-local lambda expression cannot have a capture-default}}
    int in_initializer = YES();
  };
};
static_assert(ClassScope::static_member == 0);

template <class T>
struct ClassTemplateScope {
  static constexpr int static_member = NO(); // plain-error {{non-local lambda expression cannot have a capture-default}}
  static constexpr int static_member_at_instantiation = NO_AT_INSTANTIATION(); // plain-error {{non-local lambda expression cannot have a capture-default}}
  void default_argument(int = NO()) {} // plain-error {{non-local lambda expression cannot have a capture-default}}
  int in_initializer = YES();
  void member() { (void)YES(); (void)YES_AT_INSTANTIATION(); }
};
template struct ClassTemplateScope<int>;
static_assert(ClassTemplateScope<int>::static_member == 0);
static_assert(ClassTemplateScope<long>::static_member_at_instantiation == 0);

// ---------------------------------------------------------------------------
// A function that can use `this` in its declarator: the compiler lets a lambda
// capture there (CWG1632), and so does the macro.

struct DeclaratorOfAMemberFunction {
  void f() noexcept(YES() == 1);
  auto g() const -> decltype(YES());
  void h(int a = 0) noexcept(noexcept(a) && YES() == 1);
  static void static_noexcept() noexcept(YES() == 1);
  static auto static_trailing_return() -> decltype(YES());
};

// ---------------------------------------------------------------------------
// Templates: a macro whose arguments do not wait for the instantiation answers
// in the template, one that waits answers for the instantiation.

template <class T>
void function_template() {
  (void)YES();
  (void)YES_AT_INSTANTIATION();
  { (void)YES_AT_INSTANTIATION(); }
  auto l = [] { return YES_AT_INSTANTIATION(); };
  (void)l;
  struct Local {
    int m = YES_AT_INSTANTIATION();
  };
  (void)Local{};
}
template void function_template<int>();
template void function_template<char>();

template <class T>
struct MemberOfClassTemplate {
  void member() { (void)YES(); (void)YES_AT_INSTANTIATION(); }
  Members m = Members(YES());
  consteval { (void)YES_AT_INSTANTIATION(); }
};
template struct MemberOfClassTemplate<int>;

// ---------------------------------------------------------------------------
// Contract assertions are checked as part of the function's body.

void contract_assertion(int x) {
  contract_assert(YES() == 1);
}
int contract_precondition(int x) pre(YES() == 1) post(r : YES() == 1) { return x; }
struct MemberContract {
  void f(int x) pre(YES() == 1) {}
};

// ---------------------------------------------------------------------------
// Expansion statements.

void expansion_statement() {
  template for (constexpr int i : {1, 2}) {
    (void)YES();
    static_assert(i > 0);
  }
}

// ---------------------------------------------------------------------------
// Called outside the body of a macro it answers for the point of the
// evaluation, as current_function() does.

consteval bool ask() { return mx::__lambda_may_capture(); }
constexpr bool asked_at_namespace = ask();
static_assert(!asked_at_namespace);
template <class T> constexpr bool asked_in_variable_template = ask();
static_assert(!asked_in_variable_template<int>);
void ask_in_function() {
  static_assert(ask());
  constexpr bool b = ask();
  static_assert(b);
}
consteval { static_assert(ask()); }
struct AskInClass {
  static constexpr bool at_class = ask();
  consteval { static_assert(ask()); }
};
static_assert(!AskInClass::at_class);

// The helper called from a consteval function the macro calls sees the
// invocation of the macro.
consteval bool through_helper() { return ask(); }
__macro helper_yes() {
  if (!through_helper())
    std::constexpr_error_str("lambda_may_capture", "a lambda may not capture here");
  return ^^{ [&] { return 1; }() };
}
void helper_in_function() { (void)helper_yes!(); }
consteval { (void)helper_yes!(); }

// ---------------------------------------------------------------------------
// While the editor completes inside the arguments of a macro the body is
// evaluated as well, and answers.

__macro complete_capture(sm::token_sequence ts) {
  if (mx::__is_completion(ts[0]))
    (void)mx::__complete(ts[0], mx::__lambda_may_capture() ? "may_capture" : "no_capture", "insert",
                         mx::__completion_kind::property);
  return ^^{ 0 };
}
void completion_in_function() { (void)complete_capture!(hx_); }
constexpr int completion_at_namespace = complete_capture!(hx_);
// COMPLETE-FUNCTION: remark: macro completion kind=2 label=may_capture
// COMPLETE-NAMESPACE: remark: macro completion kind=2 label=no_capture

// ---------------------------------------------------------------------------
// The body of a requires-expression is no block scope: Sema::createLambdaClosureType
// stops at it, so a capture-default is rejected there unless 'this' can be used
// (CWG1632: a non-static member function).

void requires_body_in_function() {
  constexpr bool b = requires { NO(); }; // plain-error {{non-local lambda expression cannot have a capture-default}}
  (void)b;
}
template <class T> void requires_body_in_template() {
  constexpr bool b = requires { NO(); }; // plain-error {{non-local lambda expression cannot have a capture-default}}
  (void)b;
}
template <class T> void requires_body_in_if_constexpr() {
  if constexpr (requires { NO(); }) {} // plain-error {{non-local lambda expression cannot have a capture-default}}
}
void requires_nested_requirement() {
  constexpr bool b = requires { requires (NO() == 0); }; // plain-error {{non-local lambda expression cannot have a capture-default}}
  (void)b;
}
struct RequiresBody {
  static void in_static_member() {
    constexpr bool b = requires { NO(); }; // plain-error {{non-local lambda expression cannot have a capture-default}}
    (void)b;
  }
  void in_member() {
    constexpr bool b = requires { YES(); };
    (void)b;
  }
};
