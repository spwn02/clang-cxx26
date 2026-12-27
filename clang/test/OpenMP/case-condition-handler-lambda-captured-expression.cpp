// RUN: %clang_cc1 -std=c++2d -verify -fopenmp -fsyntax-only %s
// RUN: %clang_cc1 -std=c++2d -verify -fopenmp -emit-llvm -o /dev/null %s
// expected-no-diagnostics

// A clause of an OpenMP directive whose expression is evaluated before the
// region (schedule, dist_schedule, device, num_teams, thread_limit) is
// captured in a variable that the directive declares (`.capture_expr.`). A
// directive in a lambda in the handler of an expanded case condition, or in an
// arm of a match, is made again for each candidate, and the clause with it: the
// copy named the variable that the directive of the lambda that was parsed
// declares ("reference to local variable '.capture_expr.' declared in enclosing
// lambda expression"). The variable of the copy is one of its own.

struct P { int a, b; };

void schedule(P p, int *x) {
  if (case [0, int v] or [int v, 0] = p) {
    [&] {
#pragma omp parallel for schedule(static, v)
      for (int i = 0; i < 4; ++i)
        x[i] = v;
    }();
  }
}

void dist_schedule(P p, int *x) {
  if (case [0, int v] or [int v, 0] = p) {
    [&] {
#pragma omp target teams distribute dist_schedule(static, v) map(tofrom : x[0 : 4])
      for (int i = 0; i < 4; ++i)
        x[i] = v;
    }();
  }
}

void device(P p, int *x) {
  if (case [0, int v] or [int v, 0] = p) {
    [&] {
#pragma omp target device(v) map(tofrom : x[0 : 4])
      x[0] = v;
    }();
  }
}

void teams(P p, int *x) {
  if (case [0, int v] or [int v, 0] = p) {
    [&] {
#pragma omp target map(tofrom : x[0 : 4])
#pragma omp teams num_teams(v) thread_limit(v + 1)
      x[0] = v;
    }();
  }
}

// The handler of a while statement, and an arm of a match.
void in_while(P p, int *x) {
  while (case [0, int v] or [int v, 0] = p) {
    [&] {
#pragma omp parallel for schedule(dynamic, v)
      for (int i = 0; i < 4; ++i)
        x[i] = v;
    }();
    break;
  }
}

int in_match(P p, int *x) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => [&] {
#pragma omp parallel for schedule(static, v)
      for (int i = 0; i < 4; ++i)
        x[i] = v;
      return v;
    }();
    case _ => -1;
  };
}

// Without a lambda, as before.
void plain(P p, int *x) {
  if (case [0, int v] or [int v, 0] = p) {
#pragma omp parallel for schedule(static, v)
    for (int i = 0; i < 4; ++i)
      x[i] = v;
  }
}

// A lambda that is stored in a variable (its initializer is transformed apart
// from the declaration), copied by value, and in an arm of a match.
void stored(P p, int *x) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
#pragma omp parallel for schedule(static, v)
      for (int i = 0; i < 4; ++i)
        x[i] = v;
    };
    l();
  }
}

void stored_copy(P p, int *x) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [=] {
#pragma omp parallel for schedule(static, v)
      for (int i = 0; i < 4; ++i)
        x[i] = v;
    };
    l();
  }
}

int stored_in_arm(P p, int *x) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => do {
      auto l = [&] {
#pragma omp parallel for schedule(static, v)
        for (int i = 0; i < 4; ++i)
          x[i] = v;
      };
      l();
      do_return 1;
    };
    case _ => 0;
  };
}
