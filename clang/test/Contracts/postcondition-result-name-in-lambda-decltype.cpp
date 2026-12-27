// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// decltype((x)) of an entity that a lambda captures by copy is the type of the
// member of the closure type that is declared for the capture, with the const
// that the call operator that is not mutable adds ([expr.prim.lambda.capture]):
// the result of a postcondition is such an entity (it is not a variable, but it
// has automatic storage duration and is captured like a variable is), and the
// type of it was the one of the result.

template <class A, class B> inline constexpr bool same = false;
template <class A> inline constexpr bool same<A, A> = true;

int copy(const int q) post(r : [r] { static_assert(same<decltype((r)), const int &>); return true; }()) { return q; }
int copy_default(const int q) post(r : [=] { static_assert(same<decltype((r)), const int &>); return true; }()) { return q; }
int copy_mutable(const int q) post(r : [r]() mutable { static_assert(same<decltype((r)), int &>); return true; }()) { return q; }
int copy_generic(const int q) post(r : [r](auto) { static_assert(same<decltype((r)), const int &>); return true; }(1)) { return q; }
int reference(const int q) post(r : [&r] { static_assert(same<decltype((r)), const int &>); return true; }()) { return q; }
int reference_default(const int q) post(r : [&] { static_assert(same<decltype((r)), const int &>); return true; }()) { return q; }
int init_capture(const int q) post(r : [r = r] { static_assert(same<decltype((r)), const int &>); return true; }()) { return q; }
// The type that is not parenthesized is the type of the entity.
int declared(const int q) post(r : [r] { static_assert(same<decltype(r), int>); return true; }()) { return q; }
// The same for a parameter.
int parameter(int p) pre([p] { static_assert(same<decltype((p)), const int &>); return true; }()) { return p; }

// The type of the result of a function that returns a reference to const is
// 'const int' (the deduced one is already const): it is not 'const const int'
// in a diagnostic.
auto &deduced_const(const int &a) post(r : r.nope) { return a; } // expected-error {{member reference base type 'const int' is not a structure or union}}
auto &deduced(int &a) post(r : r.nope) { return a; } // expected-error {{member reference base type 'const int' is not a structure or union}}
const int &declared_const(const int &a) post(r : r.nope) { return a; } // expected-error {{member reference base type 'const int' is not a structure or union}}
