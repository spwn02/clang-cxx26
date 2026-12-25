// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// The explicit result type of a match in a template can name a template
// parameter. An instantiation has to use the substituted type: the match is
// then not dependent, so it can be constant evaluated, and the handlers are
// converted to the result type.

template <class T>
constexpr T pick(int n, T a, T b) {
  return match (n) -> T { case 0 => a; case _ => b; };
}
static_assert(pick(0, 1, 2) == 1);
static_assert(pick(1, 1, 2) == 2);
static_assert(pick(0, 1.5, 2.5) == 1.5);

// The written type is a template-id over the parameter.
template <class T> struct Box { T v; };

template <class T>
constexpr Box<T> boxed(int n, T a, T b) {
  return match (n) -> Box<T> { case 0 => Box<T>{a}; case _ => Box<T>{b}; };
}
static_assert(boxed(0, 1, 2).v == 1);
static_assert(boxed(1, 1, 2).v == 2);

// The handlers are converted to the substituted result type.
template <class R>
constexpr R widen(int n) {
  return match (n) -> R { case 0 => 1; case _ => 2; };
}
static_assert(widen<long>(0) == 1L);
static_assert(widen<long>(1) == 2L);
static_assert(__is_same(decltype(widen<long>(0)), long));

template <class R>
constexpr bool type_of_match(int n) {
  return __is_same(decltype(match (n) -> R { case _ => R(); }), R);
}
static_assert(type_of_match<int>(0));
static_assert(type_of_match<long>(0));
static_assert(type_of_match<Box<char>>(0));

// A handler that cannot convert is diagnosed when the template is
// instantiated, with the substituted type.
struct NoConversion {};
// expected-note@-1 {{candidate constructor (the implicit copy constructor) not viable: no known conversion from 'int' to 'const NoConversion &' for 1st argument}}
// expected-note@-2 {{candidate constructor (the implicit move constructor) not viable: no known conversion from 'int' to 'NoConversion &&' for 1st argument}}

template <class R>
constexpr R cannot_convert(int n) {
  return match (n) -> R { case _ => 1; };
  // expected-error@-1 {{no viable conversion from 'int' to 'NoConversion'}}
}
// expected-note@+1 {{in instantiation of function template specialization 'cannot_convert<NoConversion>' requested here}}
auto bad = cannot_convert<NoConversion>(0);

// Unchanged: a constexpr selection, a placeholder result type, and a result
// type that does not depend on a template parameter.
template <int I>
constexpr int selected() {
  return match constexpr (I) -> int { case 0 => 1; case _ => 2; };
}
static_assert(selected<0>() == 1);
static_assert(selected<1>() == 2);

template <class T>
constexpr auto deduced(int n, T a, T b) {
  return match (n) -> auto { case 0 => a; case _ => b; };
}
static_assert(deduced(0, 3, 4) == 3);
static_assert(deduced(1, 3, 4) == 4);

template <class T>
constexpr unsigned fixed(int n, T a) {
  return match (n) -> unsigned { case 0 => sizeof(T); case _ => a; };
}
static_assert(fixed(0, 7) == sizeof(int));
static_assert(fixed(1, 7) == 7u);

// The statement form has no result type to substitute.
template <class T>
constexpr T statement(int n, T a, T b) {
  match (n) {
    case 0 => return a;
    case _ => return b;
  }
}
static_assert(statement(0, 5, 6) == 5);
static_assert(statement(1, 5, 6) == 6);

// A generic lambda inside a template: the result type is substituted in two
// stages, the enclosing template first and the lambda's own parameters when it
// is called. The second stage has to start from the type the first one produced.
constexpr auto nested_lambdas = [](auto a) {
  return [](auto b) { return match (0) -> decltype(b) { case _ => b; }; };
};
static_assert(nested_lambdas(1)(5L) == 5L);
static_assert(__is_same(decltype(nested_lambdas(1)(5L)), long));

template <class T>
constexpr T lambda_called_in_template(T a) {
  auto l = [](auto u) { return match (0) -> decltype(u) { case _ => u; }; };
  return l(a);
}
static_assert(lambda_called_in_template(5) == 5);

template <class A, class B> struct Two { A a; B b; };

template <class T>
constexpr auto lambda_with_both_levels() {
  return []<class U>(U u) {
    return match (0) -> Two<T, U> { case _ => Two<T, U>{T(1), u}; };
  };
}
static_assert(__is_same(decltype(lambda_with_both_levels<char>()(5L)), Two<char, long>));
static_assert(lambda_with_both_levels<char>()(5L).b == 5L);

template <class T>
constexpr auto lambda_result_is_its_parameter() {
  return []<class U>(U u) { return match (0) -> U { case _ => u; }; };
}
static_assert(__is_same(decltype(lambda_result_is_its_parameter<char>()(5L)), long));

template <class T> struct HasLambda {
  constexpr auto get() const {
    return [](auto u) { return match (0) -> decltype(u) { case _ => u; }; };
  }
};
static_assert(HasLambda<int>().get()(7L) == 7L);

template <class T>
constexpr auto lambda_variable = [](auto u) { return match (0) -> decltype(u) { case _ => u; }; };
static_assert(lambda_variable<int>(3L) == 3L);
