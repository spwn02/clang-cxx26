// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A pack of an enclosing template that is named only in the guard of an arm of a
// match expression (or in a handler that does not depend on a type) is expanded
// by the fold or the pack expansion that holds the match, as it is when a lambda
// names it. The guard is a full-expression, which diagnosed the pack before the
// expansion that holds the match had the chance to expand it, and a lambda
// around the fold was marked as having an unexpanded pack (an assertion in the
// check of the return statement). The check is made where the full-expression
// of the match ends, and the packs that the pattern declares are told by the
// parser.

// Guards.
template <int... Ns> constexpr bool any_greater(int v) {
  return (... || (match (v) -> bool { case 1 if (Ns > 1) => true; case _ => false; }));
}
static_assert(any_greater<1, 2>(1));
static_assert(!any_greater<1>(1));
static_assert(!any_greater<5, 6>(2));

template <class... Ts> constexpr int sum_of_big(int v) {
  return (0 + ... + (match (v) -> int { case 1 if (sizeof(Ts) > 1) => 10; case _ => 1; }));
}
static_assert(sum_of_big<char, int, long>(1) == 1 + 10 + 10);
static_assert(sum_of_big<char, int, long>(2) == 3);

template <class... Ts> constexpr int count_greater(int v, Ts... ts) {
  return (0 + ... + (match (v) -> int { case int q if (q > ts) => 1; case _ => 0; }));
}
static_assert(count_greater(5, 1, 7, 4) == 2);

// A binding of the pattern, and the pack, in the guard.
template <int... Ns> constexpr int sum_of_bound(int v) {
  return (0 + ... + (match (v) -> int { case int q if (q == Ns) => q; case _ => 0; }));
}
static_assert(sum_of_bound<1, 2, 3>(2) == 2);

// The guard of a match test.
template <int... Ns> constexpr int count_of_tests(int v) {
  return (0 + ... + (match (v, case int q if (q > Ns)) ? 1 : 0));
}
static_assert(count_of_tests<1, 5, 9>(6) == 2);

// A lambda in the guard.
template <int... Ns> constexpr int count_of_lambdas(int v) {
  return (0 + ... + (match (v) -> int { case int q if ([&] { return q > Ns; }()) => 1; case _ => 0; }));
}
static_assert(count_of_lambdas<1, 5, 9>(6) == 2);

// A handler that is not dependent on a type.
template <int... Ns> constexpr bool any_greater_by_handler(int v) {
  return (... || (match (v) -> bool { case 1 => Ns > 1; case _ => false; }));
}
static_assert(any_greater_by_handler<1, 2>(1));
static_assert(!any_greater_by_handler<1>(1));

template <class... Ts> constexpr bool any_big_by_handler(int v) {
  return (... || (match (v) -> bool { case 1 => sizeof(Ts) > 4; case _ => false; }));
}
static_assert(any_big_by_handler<char, long>(1));
static_assert(!any_big_by_handler<char, short>(1));

// In a pack expansion, not in a fold.
constexpr int add(int a, int b, int c) { return a + b + c; }
template <int... Ns> constexpr int by_arguments(int v) {
  return add(match (v) -> int { case int q if (q > Ns) => 1; case _ => 0; }...);
}
static_assert(by_arguments<1, 5, 9>(6) == 2);

// In a lambda.
template <int... Ns> constexpr int in_a_lambda(int v) {
  return [&] {
    return (0 + ... + (match (v) -> int { case int q if (q > Ns) => 1; case _ => 0; }));
  }();
}
static_assert(in_a_lambda<1, 5, 9>(6) == 2);

// A pack that nothing expands is told, where the full-expression of the match ends.
template <int... Ns> bool unexpanded_guard(int v) {
  return match (v) -> bool { case 1 if (Ns > 1) => true; case _ => false; }; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}

template <int... Ns> bool unexpanded_handler(int v) {
  return match (v) -> bool { case 1 => Ns > 1; case _ => false; }; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}

// A pack that the pattern declares has no expansion outside the arm.
struct Pair { int a; int b; };

template <int... Ns> constexpr int pattern_pack_in_guard(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto &&...rest] if (rest > 1) => 1; case _ => 0; })); // expected-error {{expression contains unexpanded parameter pack 'rest'}}
}

template <int... Ns> constexpr int pattern_pack_in_init_statement(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto &&...rest] if (static_cast<void>(rest); true) => 1; case _ => 0; })); // expected-error {{expression contains unexpanded parameter pack 'rest'}}
}

template <int... Ns> constexpr int pattern_pack_in_condition_variable(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto &&...rest] if (int k = rest) => 1; case _ => 0; })); // expected-error {{expression contains unexpanded parameter pack 'rest'}}
}

template <int... Ns> constexpr int pattern_pack_in_test(Pair w) {
  return (0 + ... + (match (w, case [auto &&...rest] if (rest > 1)) ? 1 : 0)); // expected-error {{expression contains unexpanded parameter pack 'rest'}}
}

// A lambda in the guard has packs of its own: one that nothing in the lambda
// expands is told where it is named.
template <int... Ns> constexpr int pack_of_a_lambda_in_the_guard(int v) {
  return (0 + ... + (match (v) -> int { case 1 if ([](auto... xs) { return xs; }(Ns) > 0) => 1; case _ => 0; })); // expected-error {{expression contains unexpanded parameter pack 'xs'}}
}

// The guard of a statement is a full-expression: it is told where it is.
template <int... Ns> int statement(int v) {
  match (v) {
    case 1 if (Ns > 1) => return 1; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
    case _ => return 0;
  }
}

// Where the match is in other contexts.
template <int... Ns> constexpr bool nested(int v) {
  return (... || (match (v) -> bool { case int q if (match (q) -> bool { case 1 if (Ns > 1) => true; case _ => false; }) => true; case _ => false; }));
}
static_assert(nested<1, 2>(1));
static_assert(!nested<1>(1));

template <int... Ns> constexpr bool statement_in_lambda(int v) {
  return (... || [&] { match (v) { case 1 if (Ns > 1) => return true; case _ => return false; } }());
}
static_assert(statement_in_lambda<1, 2>(1));
static_assert(!statement_in_lambda<1>(1));

constexpr auto own_pack = [](auto... xs) {
  return (... || (match (1) -> bool { case 1 if (xs > 1) => true; case _ => false; }));
};
static_assert(own_pack(1, 2));
static_assert(!own_pack(1));

template <int... Ns> constexpr bool empty_pack(int v) {
  return (... || (match (v) -> bool { case 1 if (Ns > 1) => true; case _ => false; }));
}
static_assert(!empty_pack<>(1));

template <int... Ns> constexpr int braces() {
  int a[] = { (match (1) -> int { case int q if (q < Ns) => Ns; case _ => 0; })... };
  return a[0] + a[1];
}
static_assert(braces<3, 0>() == 3);

template <int... Ns> constexpr int constexpr_match() {
  return (0 + ... + (match constexpr (1) -> int { case 1 if (Ns > 1) => 10; case _ => 1; }));
}
static_assert(constexpr_match<1, 2, 3>() == 1 + 10 + 10);

struct W { template <int... Ns> static constexpr int f(int v) {
  return (0 + ... + (match (v) -> int { case int q if (q > Ns) => 1; case _ => 0; }));
} };
static_assert(W::f<1, 5, 9>(6) == 2);

template <int N> struct S {
  template <int... Ns> static constexpr int f(int v) {
    return (0 + ... + (match (v) -> int { case int q if (q > Ns + N) => 1; case _ => 0; }));
  }
};
static_assert(S<1>::f<1, 5, 9>(6) == 1);

// A do-expression, a lambda, a match and an expansion statement nested in the
// arm. The statements of a do-expression and of a lambda are checked for the
// packs they name by their own, which carry the pack out to the arm, and the arm
// carries it out to the expansion that holds the match: the same code without
// the match (the plain_ functions) is expanded in the same way.


// 0. the statements of a do-expression in a handler and in a guard, with no
// lambda between the match and the pack: the do-expression carries the pack out
// to the arm (the plain_ function is the same code without the match).
template <int... Ns> constexpr int do_handler(int v) {
  return (0 + ... + (match (v) -> int { case 1 => do -> int { int k = Ns; do_return k * 2; }; case _ => 0; }));
}
static_assert(do_handler<1, 2, 3>(1) == 12);
template <int... Ns> constexpr int do_guard(int v) {
  return (0 + ... + (match (v) -> int { case 1 if (do -> bool { bool k = Ns > 1; do_return k; }) => Ns; case _ => 0; }));
}
static_assert(do_guard<1, 2, 3>(1) == 5);
template <int... Ns> constexpr int do_stmt(int v) {
  return (0 + ... + (match (v) -> int { case 1 => do -> int { int t = 0; t += Ns; if (Ns > 1) t += 10; do_return t; }; case _ => 0; }));
}
static_assert(do_stmt<1, 2, 3>(1) == 26);
template <int... Ns> constexpr int plain_do() {
  return (0 + ... + do -> int { int t = 0; t += Ns; if (Ns > 1) t += 10; do_return t; });
}
static_assert(plain_do<1, 2, 3>() == 26);

// 1. a do-expression in a guard, in a lambda
template <int... Ns> constexpr int do_in_guard_in_lambda(int v) {
  return (0 + ... + [&] { return match (v) -> int { case 1 if (do -> bool { bool k = Ns > 1; do_return k; }) => Ns; case _ => 0; }; }());
}
static_assert(do_in_guard_in_lambda<1, 2, 3>(1) == 5);
template <int... Ns> constexpr int plain_do_in_lambda() {
  return (0 + ... + [&] { return do -> int { bool k = Ns > 1; do_return k ? Ns : 0; }; }());
}
static_assert(plain_do_in_lambda<1, 2, 3>() == 5);
template <int... Ns> constexpr int do_stmt_in_guard_in_lambda(int v) {
  return (0 + ... + [&] { return match (v) -> int { case 1 if (do -> bool { int t = 0; t += Ns; do_return t > 1; }) => Ns; case _ => 0; }; }());
}
static_assert(do_stmt_in_guard_in_lambda<1, 2, 3>(1) == 5);
template <int... Ns> constexpr int lambda_in_guard_in_do(int v) {
  return (0 + ... + (do -> int { do_return match (v) -> int { case 1 if ([&] { return Ns > 1; }()) => Ns; case _ => 0; }; }));
}
static_assert(lambda_in_guard_in_do<1, 2, 3>(1) == 5);

// 2. a lambda in a do-expression, in a handler
template <int... Ns> constexpr int lambda_in_do_in_handler(int v) {
  return (0 + ... + (match (v) -> int { case 1 => do -> int { auto l = [&] { return Ns * 2; }; do_return l(); }; case _ => 0; }));
}
static_assert(lambda_in_do_in_handler<1, 2, 3>(1) == 12);
template <int... Ns> constexpr int plain_lambda_in_do() {
  return (0 + ... + (do -> int { auto l = [&] { return Ns * 2; }; do_return l(); }));
}
static_assert(plain_lambda_in_do<1, 2, 3>() == 12);
template <int... Ns> constexpr int lambda_in_do_in_guard(int v) {
  return (0 + ... + (match (v) -> int { case 1 if (do -> bool { auto l = [&] { return Ns; }; do_return l() > 1; }) => Ns; case _ => 0; }));
}
static_assert(lambda_in_do_in_guard<1, 2, 3>(1) == 5);

// 3. a match in a do-expression, in a match
template <int... Ns> constexpr int match_in_do_in_match(int v) {
  return (0 + ... + (match (v) -> int { case 1 => do -> int { do_return match (v) -> int { case 1 if (Ns > 1) => Ns; case _ => 0; }; }; case _ => 0; }));
}
static_assert(match_in_do_in_match<1, 2, 3>(1) == 5);
template <int... Ns> constexpr int plain_match_in_do(int v) {
  return (0 + ... + (do -> int { do_return match (v) -> int { case 1 if (Ns > 1) => Ns; case _ => 0; }; }));
}
static_assert(plain_match_in_do<1, 2, 3>(1) == 5);
template <int... Ns> constexpr int match_in_do_in_guard(int v) {
  return (0 + ... + (match (v) -> int { case 1 if (do -> bool { do_return match (v) -> bool { case 1 if (Ns > 1) => true; case _ => false; }; }) => Ns; case _ => 0; }));
}
static_assert(match_in_do_in_guard<1, 2, 3>(1) == 5);

// 4. template for in a do-expression, in a handler
template <int... Ns> constexpr int template_for_in_do_in_handler(int v) {
  return (0 + ... + (match (v) -> int { case 1 => do -> int { int t = 0; template for (auto x : {1, 2}) { t += x * Ns; } do_return t; }; case _ => 0; }));
}
static_assert(template_for_in_do_in_handler<1, 2, 3>(1) == 18);
template <int... Ns> constexpr int plain_template_for_in_do() {
  return (0 + ... + (do -> int { int t = 0; template for (auto x : {1, 2}) { t += x * Ns; } do_return t; }));
}
static_assert(plain_template_for_in_do<1, 2, 3>() == 18);

// The pattern's own pack, expanded inside the arm, next to a pack of the template.
template <int... Ns> constexpr int own_pack_in_do_in_guard(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto... r] if (do -> bool { do_return ((r > 0) && ...); }) => Ns; case _ => 0; }));
}
static_assert(own_pack_in_do_in_guard<1, 2, 3>({1, 2}) == 6);
template <int... Ns> constexpr int own_pack_in_do_in_handler(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto... r] => do -> int { int t = 0; ((t += r), ...); do_return t + Ns; }; }));
}
static_assert(own_pack_in_do_in_handler<1, 2, 3>({1, 2}) == 3 + 1 + 3 + 2 + 3 + 3);
template <int... Ns> constexpr int own_pack_in_init(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto... r] if (int z = (r + ...) + Ns; z > 4) => z; case _ => 0; }));
}
static_assert(own_pack_in_init<1, 2, 3>({1, 2}) == 0 + 5 + 6);

// A variable that the guard declares and whose initializer names a pack.
template <class... Ts> constexpr int init_statement(int v) {
  return (0 + ... + (match (v) -> int { case int q if (int z = sizeof(Ts); z > q) => z; case _ => 0; }));
}
static_assert(init_statement<char, int, long>(1) == 4 + 8);
template <class... Ts> constexpr int condition_variable(int v, Ts... t) {
  return (0 + ... + (match (v) -> int { case int q if (auto z = t - q) => (int)z; case _ => 0; }));
}
static_assert(condition_variable(1, 5, 1, 9L) == 4 + 8);

// Nothing expands the pack: it is told where the full-expression of the match
// ends, as it is for the same code without the match.
template <int... Ns> int do_in_guard_in_lambda_unexpanded(int v) {
  return [&] { return match (v) -> int { case 1 if (do -> bool { do_return Ns > 1; }) => 1; case _ => 0; }; }(); // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <int... Ns> int plain_do_in_lambda_unexpanded() {
  return [&] { return do -> int { do_return Ns; }; }(); // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <int... Ns> int lambda_in_do_in_handler_unexpanded(int v) {
  return match (v) -> int { case 1 => do -> int { auto l = [&] { return Ns; }; do_return l(); }; case _ => 0; }; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <int... Ns> int plain_lambda_in_do_unexpanded() {
  return do -> int { auto l = [&] { return Ns; }; do_return l(); }; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <int... Ns> int match_in_do_in_match_unexpanded(int v) {
  return match (v) -> int { case 1 => do -> int { do_return match (v) -> int { case 1 if (Ns > 1) => 1; case _ => 0; }; }; case _ => 0; }; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <int... Ns> int plain_match_in_do_unexpanded(int v) {
  return do -> int { do_return match (v) -> int { case 1 if (Ns > 1) => 1; case _ => 0; }; }; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <int... Ns> int template_for_in_do_in_handler_unexpanded(int v) {
  return match (v) -> int { case 1 => do -> int { int t = 0; template for (auto x : {1, 2}) { t += x * Ns; } do_return t; }; case _ => 0; }; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <int... Ns> int plain_template_for_in_do_unexpanded() {
  return do -> int { int t = 0; template for (auto x : {1, 2}) { t += x * Ns; } do_return t; }; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}

// A pack that the pattern declares has no expansion outside the arm, in the
// guard, in a do-expression of the guard or of the handler, also in a fold over
// a pack of the template (only the pack of the pattern is told).
template <int... Ns> constexpr int pattern_pack_in_do_in_guard(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto... r] if (do -> bool { do_return r > 0; }) => Ns; case _ => 0; })); // expected-error {{expression contains unexpanded parameter pack 'r'}}
}
template <int... Ns> constexpr int pattern_pack_in_do_in_handler(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto... r] => do -> int { do_return r + Ns; }; })); // expected-error {{expression contains unexpanded parameter pack 'r'}}
}
template <int... Ns> constexpr int pattern_pack_in_lambda_in_do(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto... r] => do -> int { auto l = [&] { return r + Ns; }; do_return l(); }; })); // expected-error {{expression contains unexpanded parameter pack 'r'}}
}
template <int... Ns> constexpr int pattern_pack_in_match_in_do(Pair w) {
  return (0 + ... + (match (w) -> int { case [auto... r] => do -> int { do_return match (w) -> int { case [auto... s] if (s > r) => Ns; case _ => 0; }; }; })); // expected-error {{expression contains unexpanded parameter pack 'r'}}
}

// A pack named by the init-statement or by the variable of the guard has no
// expansion either, as the pack of the guard.
template <int... Ns> void init_statement_unexpanded(int v) {
  (void)(match (v) -> int { case 1 if (int z = 1; z > Ns) => 1; case _ => 0; }); // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
