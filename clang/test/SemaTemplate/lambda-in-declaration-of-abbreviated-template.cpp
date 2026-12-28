// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The 'auto' of a parameter of a function is a template parameter of a level
// that no template-head opens. A generic lambda in the rest of the declaration
// has its template parameters one level further in: they had the same level, and
// the 'auto' of the lambda was the 'auto' of the function.

template <class T, class U> inline constexpr bool same = false;
template <class T> inline constexpr bool same<T, T> = true;

// In a trailing requires-clause.
constexpr int constrained(auto x) requires (sizeof([](auto y) { return y; }(x)) == 4) { return x; }
// expected-note@-1 {{candidate template ignored: constraints not satisfied [with x:auto = char]}}
// expected-note@-2 {{because 'sizeof ([](auto y)}}
static_assert(constrained(3) == 3);
int not_satisfied = constrained('a'); // expected-error {{no matching function for call to 'constrained'}}

constexpr int with_template_head(auto x) requires (sizeof([]<class U>(U y) { return y; }(x)) == 4) { return x; }
static_assert(with_template_head(3) == 3);
constexpr int two(auto x, auto w) requires (sizeof([](auto y, auto z) { return y + z; }(x, w)) == 8) { return x + w; }
static_assert(two(3, 4L) == 7);
constexpr int lambda_in_lambda(auto x)
  requires (sizeof([](auto y) { return [](auto z) { return z; }(y); }(x)) == 4) { return x; }
static_assert(lambda_in_lambda(3) == 3);
constexpr int fold(auto... x) requires ((sizeof([](auto y) { return y; }(x)) == 4) && ...) { return (x + ...); }
static_assert(fold(3, 4) == 7);
constexpr int overloaded(auto x) requires (sizeof([](auto y) { return y; }(x)) == 4) { return 4; }
constexpr int overloaded(auto x) requires (sizeof([](auto y) { return y; }(x)) == 8) { return 8; }
static_assert(overloaded(3) == 4 && overloaded(3L) == 8);

// In the trailing return type.
constexpr auto returns(auto x) -> decltype([](auto y) { return y; }(x)) { return x; }
static_assert(same<decltype(returns(3)), int> && same<decltype(returns(3L)), long>);
constexpr auto returns_long(auto x) -> decltype([](auto y) { return y; }(1L)) { return x; }
static_assert(same<decltype(returns_long(3)), long>);
constexpr auto returns_nested(auto x) -> decltype([](auto y) -> decltype([](auto z) { return z; }(y)) { return y; }(x)) { return x; }
static_assert(same<decltype(returns_nested(3)), int>);
constexpr auto returns_fold(auto... x) -> decltype(([](auto y) { return y; }(x) + ...)) { return (x + ...); }
static_assert(same<decltype(returns_fold(3, 4L)), long>);

// In the type of a later parameter and in a default argument.
constexpr int parameter(auto x, decltype([](auto y) { return y; }(x)) z) { return x + z; }
static_assert(parameter(3, 4) == 7);
constexpr int parameter_long(auto x, decltype([](auto y) { return y; }(1L)) z) { return sizeof(z); }
static_assert(parameter_long(3, 4) == sizeof(long));
constexpr int default_argument(auto x, long z = [](auto y) { return sizeof(y); }(5L)) { return x + z; }
static_assert(default_argument(3) == 3 + sizeof(long));
constexpr int function_pointer(auto x, int (*f)(int) = [](auto q) { return q + 1; }) { return f(x); }
static_assert(function_pointer(3) == 4);
constexpr int redeclared(auto x, long z = [](auto y) { return y; }(5L));
constexpr int redeclared(auto x, long z) { return x + z; }
static_assert(redeclared(3) == 8);

// In a noexcept-specifier.
void exception(auto x) noexcept(noexcept([](auto y) noexcept(sizeof(y) == 8) {}(x)));
static_assert(noexcept(exception(1LL)) && !noexcept(exception(1)));

// Member functions, constructors, friends.
struct Class {
  int value;
  constexpr Class(auto x) requires (sizeof([](auto y) { return y; }(x)) == 4) : value(x) {}
  constexpr int constrained(auto x) const requires (sizeof([](auto y) { return y; }(x)) == 4) { return x; }
  constexpr auto returns(auto x) const -> decltype([](auto y) { return y; }(x)) { return x; }
  friend constexpr int befriended(Class a, auto x) requires (sizeof([](auto y) { return y; }(x)) == 4) {
    return a.value + x;
  }
};
static_assert(Class(3).constrained(1) == 1 && befriended(Class(3), 4) == 7);
static_assert(same<decltype(Class(3).returns('a')), char>);

// A template-head and an 'auto', which are of one level.
template <class T>
constexpr int both(T t, auto x)
  requires (sizeof([](auto y) { return y; }(x)) == 4 && sizeof([](auto y) { return y; }(t)) == 8) { return x + t; }
static_assert(both(3LL, 4) == 7);
template <template <class> class V>
constexpr int template_template(auto x, V<int> v) requires (sizeof([](auto y) { return y; }(x)) == 4) { return x; }
template <class T> struct Box {};
static_assert(template_template(3, Box<int>{}) == 3);
