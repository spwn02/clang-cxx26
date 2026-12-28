// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-unknown -emit-llvm -O0 %s -o - | FileCheck %s

// A statement whose case condition selects between alternatives (an or-pattern,
// a braced alternative, a pack of an inferred arity) is expanded into one
// instantiation per candidate; the statement keeps an empty placeholder for its
// handler, and the handler lives in the instantiations. A statement in the
// handler of another such statement is transformed for every candidate of the
// outer one, and used to lose its own handler: no code was emitted for it, and
// no diagnostic. Each function calls sink() with a distinct constant from the
// innermost handler, once for each combination of candidates.

struct P { int a, b; };
struct Q { long a, b; };
int sink(int);
int use(int);

// CHECK-LABEL: define{{.*}} i32 @_Z6bracedR1PS0_(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 101)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int braced(P &p, P &q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q)
      return sink(101) + v + w;
  }
  return 0;
}

// CHECK-LABEL: define{{.*}} i32 @_Z8unbracedR1PS0_(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 102)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int unbraced(P &p, P &q) {
  if (case [0, int v] or [int v, 0] = p)
    if (case [1, int w] or [int w, 1] = q)
      return sink(102) + v + w;
  return 0;
}

// CHECK-LABEL: define{{.*}} i32 @_Z8in_whileR1PS0_(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 103)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int in_while(P &p, P &q) {
  int r = 0;
  while (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      r = sink(103) + v + w;
      break;
    }
    break;
  }
  return r;
}

// CHECK-LABEL: define{{.*}} i32 @_Z6in_forR1PS0_(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 104)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int in_for(P &p, P &q) {
  int r = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    if (case [1, int w] or [int w, 1] = q) {
      r = sink(104) + v + w + i;
      break;
    }
    break;
  }
  return r;
}

// CHECK-LABEL: define{{.*}} i32 @_Z11inner_whileR1PS0_(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 105)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int inner_while(P &p, P &q) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p) {
    while (case [1, int w] or [int w, 1] = q) {
      r = sink(105) + v + w;
      break;
    }
  }
  return r;
}

// CHECK-LABEL: define{{.*}} i32 @_Z9inner_forR1PS0_(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 106)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int inner_for(P &p, P &q) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p) {
    for (; case [1, int w] or [int w, 1] = q;) {
      r = sink(106) + v + w;
      break;
    }
  }
  return r;
}

// An inner statement that needs no expansion in an outer one that does, and the
// other way round.
// CHECK-LABEL: define{{.*}} i32 @_Z11plain_innerR1PS0_(
// CHECK-COUNT-2: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 107)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int plain_inner(P &p, P &q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] = q)
      return sink(107) + v + w;
  }
  return 0;
}

// CHECK-LABEL: define{{.*}} i32 @_Z11plain_outerR1PS0_(
// CHECK-COUNT-2: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 108)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int plain_outer(P &p, P &q) {
  if (case [0, int v] = p) {
    if (case [1, int w] or [int w, 1] = q)
      return sink(108) + v + w;
  }
  return 0;
}

// CHECK-LABEL: define{{.*}} i32 @_Z9in_branchR1PS0_(
// CHECK-COUNT-2: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 109)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int in_branch(P &p, P &q) {
  if (case [0, int v] or [int v, 0] = p) {
    return 1;
  } else {
    if (case [1, int w] or [int w, 1] = q)
      return sink(109) + w;
  }
  return 0;
}

// CHECK-LABEL: define{{.*}} i32 @_Z12three_levelsR1PS0_S0_(
// CHECK-COUNT-8: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 110)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int three_levels(P &p, P &q, P &r) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      if (case [2, int x] or [int x, 2] = r)
        return sink(110) + v + w + x;
    }
  }
  return 0;
}

// The handler of a match arm is transformed for the candidates of the arm, and
// for the candidates of the other arms.
// CHECK-LABEL: define{{.*}} i32 @_Z9match_armR1PS0_(
// CHECK-COUNT-6: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 111)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int match_arm(P &p, P &q) {
  match (p) {
    case [0, int v] or [int v, 0] => {
      if (case [1, int w] or [int w, 1] = q)
        return sink(111) + v + w;
      return 0;
    }
    case _ => return 1;
  }
}

// Any arm can be the one that makes the match need an expansion.
// CHECK-LABEL: define{{.*}} i32 @_Z14match_late_armR1PS0_(
// CHECK-COUNT-2: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 112)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int match_late_arm(P &p, P &q) {
  match (p) {
    case [7, int u] => {
      if (case [1, int w] or [int w, 1] = q)
        return sink(112) + u + w;
      return 0;
    }
    case [0, int v] or [int v, 0] => return v;
    case _ => return 1;
  }
}

// A plain match, which needs no expansion by itself.
// CHECK-LABEL: define{{.*}} i32 @_Z11match_plainR1PS0_(
// CHECK-COUNT-2: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 113)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int match_plain(P &p, P &q) {
  match (p) {
    case [7, int u] => {
      if (case [1, int w] or [int w, 1] = q)
        return sink(113) + u + w;
      return 0;
    }
    case _ => return 1;
  }
}

// if constexpr, as the outer and as the inner statement.
// CHECK-LABEL: define{{.*}} i32 @_Z15constexpr_outerR1P(
// CHECK-COUNT-2: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 114)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int constexpr_outer(P &q) {
  if constexpr (case [0, int v] or [int v, 0] = P{0, 5}) {
    if (case [1, int w] or [int w, 1] = q)
      return sink(114) + v + w;
  }
  return 0;
}

// CHECK-LABEL: define{{.*}} i32 @_Z15constexpr_innerR1P(
// CHECK-COUNT-2: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 115)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int constexpr_inner(P &p) {
  if (case [0, int v] or [int v, 0] = p) {
    if constexpr (case [1, int w] or [int w, 1] = P{1, 7})
      return sink(115) + v + w;
  }
  return 0;
}

// The rest of the condition.
// CHECK-LABEL: define{{.*}} i32 @_Z6chainsR1PS0_b(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 116)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int chains(P &p, P &q, bool b) {
  if (case [0, int v] or [int v, 0] = p and b) {
    if (case [1, int w] or [int w, 1] = q and v > 0)
      return sink(116) + v + w;
  }
  return 0;
}

// A lambda in the handler is transformed with it, and is one lambda whatever the
// number of the candidates of the outer statement ([expr.prim.lambda]: a
// lambda-expression has one closure type, and the handler is one statement):
// one call operator, with one handler for each candidate of its own statement.
// CHECK-LABEL: define{{.*}} i32 @_Z9in_lambdaR1PS0_(
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK-LABEL: define{{.*}} i32 @{{.*}}in_lambda{{.*}}clEv{{.*}}(
// CHECK-COUNT-2: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 117)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK-NOT: define{{.*}} i32 @{{.*}}in_lambda{{.*}}clEv{{.*}}(
int in_lambda(P &p, P &q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto f = [&] {
      if (case [1, int w] or [int w, 1] = q)
        return sink(117) + v + w;
      return 0;
    };
    return f();
  }
  return 0;
}

// A test (an expression) in the handler.
// CHECK-LABEL: define{{.*}} i32 @_Z15test_expressionR1PS0_(
// CHECK-COUNT-2: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 118)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
int test_expression(P &p, P &q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (match(q, case [1, int w] or [int w, 1] if (w > v)))
      return sink(118);
  }
  return 0;
}

// Templates, instantiated twice.
template <class T, class U>
int in_template(T &p, U &q) {
  if (case [0, decltype(p.a) v] or [decltype(p.a) v, 0] = p) {
    if (case [1, decltype(q.a) w] or [decltype(q.a) w, 1] = q)
      return sink(119) + v + w;
  }
  return 0;
}
int use_template(P &p, P &q, Q &r, Q &s) {
  return in_template(p, q) + in_template(r, s);
}
// CHECK-LABEL: define{{.*}} i32 @_Z11in_templateI1PS0_EiRT_RT0_(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 119)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
// CHECK-LABEL: define{{.*}} i32 @_Z11in_templateI1QS0_EiRT_RT0_(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 119)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32

// A statement that does not depend on the template parameter, in the handler of
// one that does.
template <class T>
int independent_inner(T &p, P &q) {
  if (case [0, decltype(p.a) v] or [decltype(p.a) v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q)
      return sink(120) + v + w;
  }
  return 0;
}
int use_independent(P &p, P &q, Q &r) {
  return independent_inner(p, q) + independent_inner(r, q);
}
// CHECK-LABEL: define{{.*}} i32 @_Z17independent_innerI1PEiRT_RS0_(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 120)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
// CHECK-LABEL: define{{.*}} i32 @_Z17independent_innerI1QEiRT_R1P(
// CHECK-COUNT-4: call{{.*}} i32 @_Z4sinki(i32 {{.*}} 120)
// CHECK-NOT: call{{.*}} @_Z4sinki
// CHECK: ret i32
