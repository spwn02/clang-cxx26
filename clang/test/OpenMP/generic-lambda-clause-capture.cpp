// RUN: %clang_cc1 -std=c++2d -verify -fopenmp -fsyntax-only %s
// RUN: %clang_cc1 -std=c++2d -verify -fopenmp -emit-llvm -o /dev/null %s
// expected-no-diagnostics

// The expression of a clause of an OpenMP directive is a full-expression: the
// variable that it names in the body of a generic lambda is a potential
// capture of the lambda, which the end of the full-expression processes. A
// clause that was transformed (the lambda is in a function template that is
// instantiated, in the handler of a case condition that is copied for each
// alternative of an or-pattern, in an arm of a match) was not one, and the
// lambda did not capture the variable: the specialization of the lambda for an
// argument then reported "reference to local variable 'v' declared in
// enclosing function".

template <class T> int in_template(T p) {
  int sum = 0;
  int v = p;
  auto l = [&](auto) {
#pragma omp parallel if(v) num_threads(v) reduction(+ : sum)
    { sum += 1; }
  };
  l(1);
  return sum;
}
int use_template() { return in_template(2); }

// A nested generic lambda: the outer one captures what the inner one names in
// a clause.
template <class T> int nested(T p) {
  int sum = 0;
  int v = p;
  auto outer = [&](auto) {
    auto inner = [&](auto) {
#pragma omp parallel num_threads(v) reduction(+ : sum)
      { sum += 1; }
    };
    inner(1);
  };
  outer(1);
  return sum;
}
int use_nested() { return nested(2); }

// Another clause, and the variable that is captured by copy.
template <class T> int by_copy(T p, int *x) {
  int v = p;
  auto l = [=](auto) {
#pragma omp parallel for schedule(static, v)
    for (int i = 0; i < 4; ++i)
      x[i] = v;
  };
  l(1);
  return x[0];
}
int use_by_copy(int *x) { return by_copy(2, x); }

// The handler of a case condition with an or-pattern, which is made for each
// alternative, and an arm of a match.
struct P { int a, b; };

int in_if(P p) {
  int sum = 0;
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&](auto) {
#pragma omp parallel if(v) reduction(+ : sum)
      { sum += 1; }
    };
    l(1);
    return sum;
  }
  return 0;
}

int in_outer_variable(P p) {
  int sum = 0;
  int w = 3;
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&](auto) {
#pragma omp parallel num_threads(w) reduction(+ : sum)
      { sum += 1; }
    };
    l(1);
    return sum;
  }
  return 0;
}

int in_match(P p) {
  int sum = 0;
  match (p) {
    case [0, int v] or [int v, 0] => {
      auto l = [&](auto) {
#pragma omp parallel num_threads(v) reduction(+ : sum)
        { sum += 1; }
      };
      l(1);
    }
    case _ => {}
  }
  return sum;
}

int in_while(P p) {
  int sum = 0;
  while (case [0, int v] or [int v, 0] = p) {
    auto l = [&](auto) {
#pragma omp parallel num_threads(v) reduction(+ : sum)
      { sum += 1; }
    };
    l(1);
    break;
  }
  return sum;
}

// Without a lambda, and with a lambda that is not generic, as before.
template <class T> int plain(T p) {
  int sum = 0;
  int v = p;
#pragma omp parallel num_threads(v) reduction(+ : sum)
  { sum += 1; }
  auto l = [&] {
#pragma omp parallel num_threads(v) reduction(+ : sum)
    { sum += 1; }
  };
  l();
  return sum;
}
int use_plain() { return plain(2); }
