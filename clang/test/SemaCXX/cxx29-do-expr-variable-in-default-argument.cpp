// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The body of a do-expression in the default argument of a function template, or
// of a lambda, declares variables that are in no function of the program: the
// caller evaluates the default argument ([dcl.fct.default]). They were variables
// of the function template that the default argument is instantiated in, or of
// the function around the lambda, and the constant evaluation of a call looked
// for them in the frame of that function ("read of non-const variable").

template <class T> constexpr int f(T, int x = do { int r = sizeof(T); ++r; do_return r; }) { return x; }
constexpr int function_template() { return f('a') + 10 * f(short()); }
static_assert(function_template() == 32);

struct C {
  template <class T> static constexpr int s(int x = do { int r = sizeof(T); do_return r; }) { return x; }
  template <class T> constexpr int m(int x = do { T r = 3; do_return r; }) const { return x; }
};
constexpr int member_templates() { return C::s<char>() + 10 * C().m<short>(); }
static_assert(member_templates() == 31);

constexpr int generic_lambda() {
  return [](auto a, int x = do { decltype(a) r = 1; r += 2; do_return r; }) { return x; }(1);
}
static_assert(generic_lambda() == 3);

constexpr int lambda() {
  return [](int x = do { int r = 1; do_return r; }) { return x; }();
}
static_assert(lambda() == 1);

template <class T> constexpr int lambda_in_template() {
  return [](int x = do { T r = 1; do_return r; }) { return x; }();
}
static_assert(lambda_in_template<int>() == 1 && lambda_in_template<short>() == 1);

template <class T> constexpr int nested(int x = do {
  int r = do { int s = sizeof(T); do_return s; } + 1;
  for (int i = 1; i != 3; ++i) r += i;
  do_return r;
}) { return x; }
constexpr int call_nested() { return nested<char>(); }
static_assert(call_nested() == 5);

template <class T> constexpr int lambda_in_body(int x = do { int r = sizeof(T); do_return [r] { return r + 1; }(); }) { return x; }
constexpr int call_lambda_in_body() { return lambda_in_body<char>(); }
static_assert(call_lambda_in_body() == 2);
