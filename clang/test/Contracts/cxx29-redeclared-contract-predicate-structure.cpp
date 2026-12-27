// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// Whether the predicate of a redeclaration is the predicate of the first
// declaration is decided by profiling both structurally (what the tokens say,
// not which declaration is which). What a lambda says is more than its
// parameters and its body, and what a do-expression or a match declares is
// more than a variable that is indexed by when it is declared: the signature
// of the call operator (the exception specification, constexpr, static,
// mutable, the requires-clause, the contracts that the lambda has itself), a
// structured binding (each one is a variable of its own, not the structure
// that declares them), a local that is static (it is not a local of the
// evaluation), a label. The first were not looked at, which accepted a
// redeclaration that was not the same predicate; the others made one that is
// the same not so, or asserted (a goto: a label was not found by the profile).
// See also cxx29-redeclared-contract-with-local-variables.cpp.

// The same.
int noexcept_same(int q) pre([](int a) noexcept { return a > 0; }(q));
int noexcept_same(int q) pre([](int a) noexcept { return a > 0; }(q)) { return q; }
int noexcept_expr_same(int q) pre([](int a) noexcept(true) { return a > 0; }(q));
int noexcept_expr_same(int q) pre([](int a) noexcept(true) { return a > 0; }(q)) { return q; }
int lambda_contract_same(int q) pre([](int a) pre(a > 0) { return a > 0; }(q));
int lambda_contract_same(int q) pre([](int a) pre(a > 0) { return a > 0; }(q)) { return q; }
int lambda_post_same(int q) pre([](int a) post(r : r > 0) { return a; }(q));
int lambda_post_same(int q) pre([](int a) post(r : r > 0) { return a; }(q)) { return q; }
int constexpr_same(int q) pre([](int a) constexpr { return a > 0; }(q));
int constexpr_same(int q) pre([](int a) constexpr { return a > 0; }(q)) { return q; }
int static_same(int q) pre([](int a) static { return a > 0; }(q));
int static_same(int q) pre([](int a) static { return a > 0; }(q)) { return q; }
int mutable_same(int q) pre([k = 1](int a) mutable { return a > k; }(q));
int mutable_same(int q) pre([k = 1](int a) mutable { return a > k; }(q)) { return q; }
struct P { int a, b; };
int binding_same(int q) pre(do { P p{q, 1}; auto [x, y] = p; do_return x > y; });
int binding_same(int q) pre(do { P p{q, 1}; auto [x, y] = p; do_return x > y; }) { return q; }
int static_local_same(int q) pre(do { static int c = 0; ++c; do_return c > 0; });
int static_local_same(int q) pre(do { static int c = 0; ++c; do_return c > 0; }) { return q; }
int goto_same(int q) pre(do { int y = q; if (y > 0) goto l; y = 1; l: do_return y > 0; });
int goto_same(int q) pre(do { int y = q; if (y > 0) goto l; y = 1; l: do_return y > 0; }) { return q; }
int shadow_same(int q) pre(do { int a = q; { int a = 2; ++a; } do_return a > 0; });
int shadow_same(int q) pre(do { int a = q; { int a = 2; ++a; } do_return a > 0; }) { return q; }

// Different.
int noexcept_diff(int q) pre([](int a) noexcept { return a > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int noexcept_diff(int q) pre([](int a) { return a > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int noexcept_expr_diff(int q) pre([](int a) noexcept(true) { return a > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int noexcept_expr_diff(int q) pre([](int a) noexcept(false) { return a > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int lambda_contract_diff(int q) pre([](int a) pre(a > 0) { return a > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int lambda_contract_diff(int q) pre([](int a) pre(a > 1) { return a > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int lambda_contract_missing(int q) pre([](int a) pre(a > 0) { return a > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int lambda_contract_missing(int q) pre([](int a) { return a > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int lambda_post_diff(int q) pre([](int a) post(r : r > 0) { return a; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int lambda_post_diff(int q) pre([](int a) post(r : r > 1) { return a; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int constexpr_diff(int q) pre([](int a) constexpr { return a > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int constexpr_diff(int q) pre([](int a) { return a > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int static_diff(int q) pre([](int a) static { return a > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int static_diff(int q) pre([](int a) { return a > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int mutable_diff(int q) pre([k = 1](int a) mutable { return a > k; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int mutable_diff(int q) pre([k = 1](int a) { return a > k; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int binding_diff(int q) pre(do { P p{q, 1}; auto [x, y] = p; do_return x > y; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int binding_diff(int q) pre(do { P p{q, 1}; auto [x, y] = p; do_return y > x; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int static_local_diff(int q) pre(do { static int c = 0; ++c; do_return c > 0; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int static_local_diff(int q) pre(do { static int c = 1; ++c; do_return c > 0; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
