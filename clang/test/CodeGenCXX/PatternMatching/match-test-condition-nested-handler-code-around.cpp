// RUN: %clang_cc1 -std=c++2d -emit-llvm -o - %s | FileCheck %s

// The conditions in the handler of an expanded one stay in the handler through
// the code around them: a statement expression, a do expression, a lambda.
// Each outer alternative has its own copy of the inner handler, and each inner
// alternative its own call (a lambda is one lambda for all the copies: it has
// one call operator, with a call for each inner alternative).
struct P { int a, b; };
int sink(int);
int statement_expression(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int r = ({
      int t = 0;
      if (case [1, int w] or [int w, 1] = q)
        t = sink(v + w);
      t;
    });
    return r;
  }
  return -1;
}
int do_expression(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int r = do {
      if (case [1, int w] or [int w, 1] = q)
        do_return sink(8 + w);
      do_return -2;
    };
    return r + v;
  }
  return -1;
}
int lambda_init(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [q] {
      if (case [1, int w] or [int w, 1] = q)
        return sink(w + 1);
      return -2;
    };
    int x = g();
    return x + v;
  }
  return -1;
}

// CHECK-LABEL: define {{.*}}@_Z20statement_expression1PS_
// CHECK-COUNT-4: call {{.*}}@_Z4sinki
// CHECK-LABEL: define {{.*}}@_Z13do_expression1PS_
// CHECK-COUNT-4: call {{.*}}@_Z4sinki
// CHECK-LABEL: define {{.*}}@_Z11lambda_init1PS_
// CHECK-LABEL: define {{.*}}@"_ZZ11lambda_init1PS_ENK{{.*}}clEv"
// CHECK-COUNT-2: call {{.*}}@_Z4sinki
// CHECK-NOT: define {{.*}}@"_ZZ11lambda_init1PS_ENK{{.*}}clEv"
