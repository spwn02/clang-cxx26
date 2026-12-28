// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// The postcondition of a function whose return type is deduced is made again
// when the type is known. A generic lambda in it that has a constraint, and
// that names the result, a variable of the lambda around it, or an
// init-capture, was rejected.

auto f(const int q) post(r: [&] { auto l = [&](auto y) requires (sizeof(y) == 4) { return r > 0; }; return l(3); }()) { return q; }
auto g(const int q) post(r: [&] { const int k = r; auto l = [&](auto y) requires (sizeof(y) == sizeof(k)) { return k > 0; }; return l(3); }()) { return q; }
auto h(const int q) post(r: [&] { auto l = [k = r](auto y) requires (sizeof(y) == sizeof(k)) { return k > 0; }; return l(3); }()) { return q; }
int use() { return f(3) + g(3) + h(3); }
