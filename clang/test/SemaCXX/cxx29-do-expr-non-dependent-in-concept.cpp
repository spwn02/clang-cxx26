// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A do-expression that is written in a template is dependent (the body may
// have a do_return whose operand depends on the template parameters), as a
// lambda-expression and a statement-expression are. The satisfaction of an
// atomic constraint that uses no template parameter of its concept is worked out
// with no template arguments, in the context that the concept is in, which is
// not a template: the do-expression that was rebuilt for it kept the depth it
// was written at and so stayed dependent, and a constraint whose expression is
// dependent is taken as satisfied ([temp.constr.atomic]: nothing is known yet).
// A function whose constraint is 'false' was a candidate for each call.

template <class T> concept False = (do { do_return false; });
template <class T> concept True = (do { do_return true; });
// The same, as a conjunction with an atomic constraint that does use T, and as a
// do-expression that uses T (that one depends on the argument, as it did).
template <class T> concept FalseAndSized = (do { do_return false; }) && sizeof(T) > 0;
template <class T> concept TrueAndSized = (do { do_return true; }) && sizeof(T) > 0;
template <class T> concept IsByte = (do { do_return sizeof(T) == 1; });
// A do-expression with local declarations and a loop, in the nested requirement
// of a requires-expression.
template <class T> concept FalseNested = requires { requires (do { int i = 0; while (i < 3) ++i; do_return i == 4; }); };
template <class T> concept TrueNested = requires { requires (do { int i = 0; while (i < 3) ++i; do_return i == 3; }); };

static_assert(!False<int>);
static_assert(True<int>);
static_assert(!FalseAndSized<int>);
static_assert(TrueAndSized<int>);
static_assert(IsByte<char>);
static_assert(!IsByte<int>);
static_assert(!FalseNested<int>);
static_assert(TrueNested<int>);

// The template is a candidate only if the constraint holds: the other overload
// is chosen when it does not (the one that takes a 'long' is a worse match for
// 1 than the template, so it is the constraint that decides).
template <class T> requires False<T> constexpr int a(T) { return 1; }
constexpr int a(long) { return 2; }
static_assert(a(1) == 2);

template <class T> requires True<T> constexpr int b(T) { return 1; }
constexpr int b(long) { return 2; }
static_assert(b(1) == 1);

template <class T> requires FalseAndSized<T> constexpr int c(T) { return 1; }
constexpr int c(long) { return 2; }
static_assert(c(1) == 2);

template <class T> requires TrueAndSized<T> constexpr int d(T) { return 1; }
constexpr int d(long) { return 2; }
static_assert(d(1) == 1);

template <class T> requires FalseNested<T> constexpr int e(T) { return 1; }
constexpr int e(long) { return 2; }
static_assert(e(1) == 2);

template <class T> constexpr int f(T) requires False<T> { return 1; }
constexpr int f(long) { return 2; }
static_assert(f(1) == 2);

template <False T> constexpr int g(T) { return 1; }
constexpr int g(long) { return 2; }
static_assert(g(1) == 2);

// A do-expression that depends on the argument decides by it.
template <class T> requires IsByte<T> constexpr int h(T) { return 1; }
constexpr int h(long) { return 2; }
static_assert(h('a') == 1);
static_assert(h(1) == 2);

// The requires-clause that is the do-expression itself, which was right.
template <class T> requires (do { do_return false; }) constexpr int i(T) { return 1; }
constexpr int i(long) { return 2; }
static_assert(i(1) == 2);

// Partial specializations of a class template and of a variable template that
// have the constraints: the one whose constraint holds is chosen.
template <class T> struct S { static constexpr int v = 0; };
template <class T> requires False<T> struct S<T *> { static constexpr int v = 1; };
template <class T> requires True<T> struct S<T *> { static constexpr int v = 2; };
static_assert(S<int *>::v == 2);
template <class T> constexpr int var = 0;
template <class T> requires False<T> constexpr int var<T *> = 1;
template <class T> requires True<T> constexpr int var<T *> = 2;
static_assert(var<int *> == 2);
