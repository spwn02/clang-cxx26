// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-llvm -o /dev/null -verify %s
// expected-no-diagnostics

// A match whose pattern variable is used in the predicate of a function
// contract specifier. The predicate of a function declarator is parsed before
// there is a function: there is no function scope, and the variables of the
// match are in the hidden function context that a match has where the current
// context is not a function (the namespace, for the declarator of a function
// at namespace scope). The check of whether a use of a variable crosses the
// boundary of the assertion (ScopeWalker in SemaContract.cpp) asserted on
// that context, as it pairs every function context with a function scope.
//
// What is diagnosed is in cxx29-match-binding-in-function-contract-errors.cpp;
// the values and the violations of what is compiled here are checked in
// Runnable/match-binding-in-function-contract.cpp.

// A precondition, a postcondition with a result name, both, in a chain with
// other operands, and the same name of a variable in two specifiers.
int pre_only(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
int post_only(const int q) post(r : match (r) { case 0 => true; case int w => w == q; }) { return q; }
int post_unnamed(const int q) post(match (q) { case 0 => true; case int w => w >= 0; }) { return q; }
int chain(const int q) pre(q > 0 && match (q) { case int w => w < 100; })
                 post(r : r > 0 && match (r) { case int w => w == q; }) { return q; }
int same_names(const int q) pre(match (q) { case int w => w > 0; })
                      pre(match (q) { case int w => w < 9; })
                      post(r : match (r) { case int w => w == q; }) { return q; }

// The first declaration has the specifier, the next does not.
int declared(int q) pre(match (q) { case 0 => false; case int w => w > 0; });
int declared(int q) { return q; }

// A deduced return type, a trailing return type, noexcept, constexpr, static,
// inline, in a namespace and a linkage specification.
auto deduced(int q) post(r : match (r) { case 0 => false; case int w => w > 0; }) { return q; }
auto trailing(int q) -> int pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
int no_except(int q) noexcept pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
constexpr int constant(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
static_assert(constant(3) == 3);
static int internal(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
namespace N {
inline int inside(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
}
extern "C" int c_function(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
extern "C++" {
int c_plus_plus(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
}
struct Friend {
  friend int friend_function(Friend, int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
};

// Every kind of pattern that declares a variable.
struct P { int a, b; };
int decomposed(P p) pre(match (p) { case [int x, int y] => x <= y; }) { return p.a; }
int guarded(int q) pre(match (q) { case int w if (w > 3) => true; case _ => false; }) { return q; }
int alternatives(P p) pre(match (p) { case [0, int v] or [int v, 0] => v > 0; case _ => true; }) { return p.a; }
int annotated(int q) pre(match (q) -> bool { case int w => w > 0; }) { return q; }
int in_condition(int q) pre(q > 0 ? match (q) { case int w => w < 100; } : false) { return q; }

// The variable is declared inside the assertion: it can be modified, as the
// variable of a do-expression is there ([expr.prim.id.unqual]). What is
// declared outside of it is still const.
int modified(int q) pre(match (q) { case 0 => false; case int w => ++w > 0; }) { return q; }
int do_modified(int q) pre(do { int y = q; ++y; do_return y > 0; }) { return q; }

// A lambda in a handler: it captures the variable.
int lambda_in_handler(int q) pre(match (q) { case 0 => false; case int w => [w] { return w > 0; }(); }) { return q; }
int lambda_by_reference(int q) pre(match (q) { case 0 => false; case int w => [&w] { return ++w > 0; }(); }) { return q; }
int lambda_in_match(int q) pre([](int z) { return match (z) { case 0 => false; case int w => w > 0; }; }(q)) { return q; }
int lambda_if_case(int q) pre([](int z) { if (case int w = z) return w > 0; return false; }(q)) { return q; }
int do_if_case(int q) pre(do { do_return match (q) { case 0 => false; case int w => w > 0; }; }) { return q; }

// A match in the body, in a contract_assert, in a lambda with a contract.
int body(int q) {
  contract_assert(match (q) { case 0 => false; case int w => w > 0; });
  contract_assert(match (q) { case int w => [w] { return w > 0; }(); });
  return match (q) { case 0 => 0; case int w => w; };
}
auto lambda = [](const int x) pre(match (x) { case 0 => false; case int w => w > 0; })
                              post(r : match (r) { case int w => w == x; }) { return x; };
auto local_lambda() {
  return [](int x) pre(match (x) { case 0 => false; case int w => w > 0; }) { return x; };
}

// Member functions: defined in the class, a constructor, a destructor, a static
// member, a member that uses a member and this, an explicit object parameter.
struct S {
  int n = 1;
  S(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) {}
  ~S() post(match (1) { case 0 => false; case int w => w > 0; }) {}
  int member(int q) pre(match (q) { case 0 => false; case int w => w > n; }) { return q; }
  int with_this(int q) const pre(match (q) { case 0 => false; case int w => w > this->n; }) { return q; }
  static int static_member(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
  int explicit_object(this const S &self, int q)
      pre(match (q) { case 0 => false; case int w => w > 0; }) { return self.n + q; }
  virtual int virtual_member(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
};

// Templates: a function template, a member of a class template, a generic
// lambda, the specifier on the first declaration only, a deduced return type.
template <class T> int function_template(T q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
template <class T> auto template_deduced(T q) post(r : match (r) { case 0 => false; case int w => w > 0; }) { return q; }
template <class T> int template_declared(T q) pre(match (q) { case 0 => false; case int w => w > 0; });
template <class T> int template_declared(T q) { return q; }
template <class T> struct Box {
  T value = 1;
  int member(T q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
  static int static_member(T q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
  int generic(T q) pre(match (q) { case 0 => false; case int w => w > 0; }) post(r : match (r) { case int w => w == q; }) { return q; }
};
auto generic_lambda = [](auto x) pre(match (x) { case 0 => false; case int w => w > 0; }) { return x; };

void use() {
  pre_only(1); post_only(1); post_unnamed(1); chain(1); same_names(1); declared(1);
  deduced(1); trailing(1); no_except(1); constant(1); internal(1); N::inside(1);
  c_function(1); c_plus_plus(1); friend_function(Friend(), 1); body(1);
  decomposed({1, 2}); guarded(5); alternatives({0, 1}); annotated(1); in_condition(1);
  modified(1); do_modified(1); lambda_in_handler(1); lambda_by_reference(1);
  lambda_in_match(1); lambda_if_case(1); do_if_case(1);
  lambda(1); local_lambda()(1); generic_lambda(1);
  S s(1); s.member(1); s.with_this(1); S::static_member(1); s.explicit_object(1);
  s.virtual_member(1);
  function_template(1); template_deduced(1); template_declared(1);
  Box<int> box; box.member(1); Box<int>::static_member(1); box.generic(1);
}
