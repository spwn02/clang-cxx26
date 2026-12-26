// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// The variables that a match or a do-expression declares at namespace scope, in
// a default member initializer or in a default argument are variables of the
// body, as those of a function are of the function: a lambda in the body that
// refers to one of them captures it.

int rt(int);

// A lambda in the handler of a match that captures a pattern variable.
int by_value = match (rt(4)) -> int { case int x => [x] { return x * 2; }(); };
int by_reference = match (rt(4)) -> int { case int x => [&x] { return x + 1; }(); };
int default_by_reference = match (rt(4)) -> int { case int x => [&] { return x * 4; }(); };
int default_by_value = match (rt(4)) -> int { case int x => [=] { return x - 1; }(); };
int init_capture = match (rt(4)) -> int { case int x => [y = x] { return y + 1; }(); };
int no_capture = match (rt(4)) -> int { case int x => [] { return 3; }(); };
int mutable_lambda = match (rt(4)) -> int { case int x => [x]() mutable { return ++x; }(); };
int guarded = match (rt(4)) -> int {
  case int x if ([x] { return x > 3; }()) => [&] { return x; }();
  case _ => 0;
};
int nested = match (rt(4)) -> int {
  case int x => [x] { return [&] { return x + 1; }(); }();
};
int in_a_subject = match ([] { return 5; }()) -> int { case int x => [&] { return x; }(); };
int two_variables = match (rt(4)) -> int {
  case int x => match (rt(5)) -> int { case int y => [x, &y] { return x + y; }(); };
};
int test_form = (match (rt(4), case int q)) ? 1 : 2;

// The same in a do-expression, where the capture was not made either.
int do_by_value = do { int t = rt(2); do_return [t] { return t * 3; }(); };
int do_by_reference = do { int t = rt(2); do_return [&t] { return t * 3; }(); };
int do_default = do { int t = rt(2); do_return [&] { return t * 3; }(); };
int do_nested = do { int t = rt(2); do_return [&] { return [=] { return t; }(); }(); };

// Variable templates, where the variable and the lambda are dependent and the
// body is not.
template <class T> T variable_template = match (T(4)) -> T {
  case int x => [x] { return x * 2; }();
};
template <class T> T variable_template_reference = match (T(4)) -> T {
  case auto x => [&] { return x * 2; }();
};
template <class T> T variable_template_do = do { T t = 2; do_return [&] { return t; }(); };
int use_templates() {
  return variable_template<int> + variable_template_reference<long> +
         variable_template_do<short>;
}

// Class scope.
struct Member {
  int a = match (rt(4)) -> int { case int x => [x] { return x; }(); };
  int b = match (rt(4)) -> int { case int x => [&] { return x; }(); };
  int c = do { int t = rt(1); do_return [&] { return t; }(); };
  static inline int d = match (rt(4)) -> int { case int x => [&] { return x; }(); };
  static const int e;
};
const int Member::e = match (rt(4)) -> int { case int x => [&] { return x; }(); };

template <class T> struct MemberTemplate {
  T a = match (T(4)) -> T { case int x => [x] { return x; }(); };
  T b = match (T(4)) -> T { case int x => [&] { return x; }(); };
  static inline T c = match (T(4)) -> T { case int x => [&] { return x; }(); };
};
MemberTemplate<int> member_template;

// Default arguments.
int default_argument(int a = match (rt(4)) -> int { case int x => [x] { return x; }(); });
int default_argument_reference(int a = match (rt(4)) -> int { case int x => [&] { return x; }(); });
int default_argument_do(int a = do { int t = rt(1); do_return [&] { return t; }(); });
template <class T>
T default_argument_template(T a = match (T(4)) -> T { case int x => [&] { return x; }(); });
int use_default_arguments() {
  return default_argument() + default_argument_reference() + default_argument_do() +
         default_argument_template<int>();
}

// A lambda in a default argument of a lambda.
auto lambda_default = [](int D = match (rt(4)) -> int { case int x => [x] { return x; }(); }) {
  return D;
};

// A lambda that does not capture the variable it refers to is wrong here as it
// is in a function.
int no_default = match (rt(4)) -> int {
  case int x => [] { return x * 2; }(); // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} expected-note {{'x' declared here}} expected-note {{lambda expression begins here}} expected-note 2 {{capture 'x' by}} expected-note 2 {{default capture by}}
};
int do_no_default = do {
  int t = rt(2);
  do_return [] { return t * 3; }(); // expected-error {{variable 't' cannot be implicitly captured in a lambda with no capture-default specified}} expected-note@-1 {{'t' declared here}} expected-note {{lambda expression begins here}} expected-note 2 {{capture 't' by}} expected-note 2 {{default capture by}}
};
template <class T> T template_no_default = match (T(4)) -> T {
  case int x => [] { return x; }(); // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} expected-note {{'x' declared here}} expected-note {{lambda expression begins here}} expected-note 2 {{capture 'x' by}} expected-note 2 {{default capture by}}
};
struct MemberNoDefault {
  int m = match (rt(4)) -> int {
    case int x => [] { return x; }(); // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} expected-note {{'x' declared here}} expected-note {{lambda expression begins here}} expected-note 2 {{capture 'x' by}} expected-note 2 {{default capture by}}
  };
};
int default_argument_no_default(int a = match (rt(4)) -> int {
  case int x => [] { return x; }(); // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} expected-note {{'x' declared here}} expected-note {{lambda expression begins here}} expected-note 2 {{capture 'x' by}} expected-note 2 {{default capture by}}
});
