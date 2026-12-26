// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// The handler of a case condition that selects between alternatives is
// transformed once for every candidate; what it holds is declared once for the
// candidates (a local class, an enumeration) or is a match that is expanded
// where it is written (an arm with an or-pattern), and the candidate that
// matched is the one that runs it. The values are those of
// SemaCXX/cxx29-case-condition-nested-match.cpp, local-types.cpp and
// or-pattern-auto.cpp, as they are computed by the emitted code.

struct P { int a, b; };
struct Q { int a; long b; };

// ---- a match in the handler -------------------------------------------------

static int in_handler(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    return match (q) {
      case [1, int w] or [int w, 2] => 1000 + v * 10 + w;
      case _ => -1;
    };
  }
  return -2;
}

// O0-LABEL: define {{.*}} @use_in_handler_first(
// O2-LABEL: define {{.*}} @use_in_handler_first(
// O2: ret i32 1034
extern "C" int use_in_handler_first() { return in_handler({0, 3}, {1, 4}); }

// O0-LABEL: define {{.*}} @use_in_handler_second(
// O2-LABEL: define {{.*}} @use_in_handler_second(
// O2: ret i32 1035
extern "C" int use_in_handler_second() { return in_handler({3, 0}, {5, 2}); }

// Both alternatives of the outer pattern match: the first binds.
// O0-LABEL: define {{.*}} @use_in_handler_both(
// O2-LABEL: define {{.*}} @use_in_handler_both(
// O2: ret i32 1004
extern "C" int use_in_handler_both() { return in_handler({0, 0}, {1, 4}); }

// The inner match selects no arm, the outer pattern does not match.
// O0-LABEL: define {{.*}} @use_in_handler_inner_none(
// O2-LABEL: define {{.*}} @use_in_handler_inner_none(
// O2: ret i32 -1
extern "C" int use_in_handler_inner_none() { return in_handler({0, 3}, {7, 7}); }

// O0-LABEL: define {{.*}} @use_in_handler_outer_none(
// O2-LABEL: define {{.*}} @use_in_handler_outer_none(
// O2: ret i32 -2
extern "C" int use_in_handler_outer_none() { return in_handler({5, 5}, {1, 4}); }

// ---- a match in a lambda in the handler -------------------------------------

static int in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto k = [] {
      P r{1, 5};
      return match (r) {
        case [1, int w] or [int w, 1] => w;
        case _ => -2;
      };
    };
    return k() * 10 + v;
  }
  return -1;
}

// O0-LABEL: define {{.*}} @use_in_lambda(
// O2-LABEL: define {{.*}} @use_in_lambda(
// O2: ret i32 -6
extern "C" int use_in_lambda() {
  // 53 + 53 + (-1) * 112, that is 106 - 112.
  return in_lambda({0, 3}) + in_lambda({3, 0}) + 112 * in_lambda({9, 9});
}

// A case condition in the arm of that match.
static int condition_in_arm_in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto k = [] {
      P r{1, 5};
      match (r) {
        case [1, int w] or [int w, 1] => {
          if (case [5, int z] or [int z, 5] = r)
            return z + w;
          return -4;
        }
        case _ => return -2;
      }
    };
    return k() + v;
  }
  return 0;
}

// The subject is {1, 5}: w is 5 (the first alternative), z is 1 (the second
// alternative of the inner pattern).
// O0-LABEL: define {{.*}} @use_condition_in_arm_in_lambda(
// O2-LABEL: define {{.*}} @use_condition_in_arm_in_lambda(
// O2: ret i32 909
extern "C" int use_condition_in_arm_in_lambda() {
  return condition_in_arm_in_lambda({0, 3}) +
         100 * condition_in_arm_in_lambda({3, 0}) +
         1000 * condition_in_arm_in_lambda({1, 1});
}

// ---- a match that is a term of the condition --------------------------------

// The terms of a condition that follow `and` are transformed with the pattern
// that was chosen for the first one: a match that is a term of its own (it is
// not a case condition) uses the variable of that candidate in its guard. The
// condition is wrapped in the cleanups of such a term, and the chain is what is
// inside.
static int standalone_after_and(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match(q, case [1, int w] if (w > v)))
    return 100 + v;
  return -1;
}

// O0-LABEL: define {{.*}} @use_standalone_first(
// O2-LABEL: define {{.*}} @use_standalone_first(
// O2: ret i32 103
extern "C" int use_standalone_first() {
  return standalone_after_and({0, 3}, {1, 4});
}

// O0-LABEL: define {{.*}} @use_standalone_second(
// O2-LABEL: define {{.*}} @use_standalone_second(
// O2: ret i32 103
extern "C" int use_standalone_second() {
  return standalone_after_and({3, 0}, {1, 5});
}

// O0-LABEL: define {{.*}} @use_standalone_guard_false(
// O2-LABEL: define {{.*}} @use_standalone_guard_false(
// O2: ret i32 -1
extern "C" int use_standalone_guard_false() {
  return standalone_after_and({0, 3}, {1, 2});
}

// The match that is a term of its own selects between alternatives too.
static int standalone_or_after_and(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match(q, case [1, int w] or [int w, 1]))
    return 100 + v;
  return -1;
}

// O0-LABEL: define {{.*}} @use_standalone_or_first(
// O2-LABEL: define {{.*}} @use_standalone_or_first(
// O2: ret i32 103
extern "C" int use_standalone_or_first() {
  return standalone_or_after_and({0, 3}, {4, 1});
}

// O0-LABEL: define {{.*}} @use_standalone_or_second(
// O2-LABEL: define {{.*}} @use_standalone_or_second(
// O2: ret i32 103
extern "C" int use_standalone_or_second() {
  return standalone_or_after_and({3, 0}, {1, 4});
}

// O0-LABEL: define {{.*}} @use_standalone_or_none(
// O2-LABEL: define {{.*}} @use_standalone_or_none(
// O2: ret i32 -1
extern "C" int use_standalone_or_none() {
  return standalone_or_after_and({3, 0}, {4, 4});
}

// ---- local classes and enumerations in the handler --------------------------

static int member_function(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    struct L {
      int m;
      int g() const { return m * 2; }
    };
    L l{v};
    return l.g() + L{1}.g();
  }
  return -1;
}

// O0-LABEL: define {{.*}} @use_member_function(
// O2-LABEL: define {{.*}} @use_member_function(
// O2: ret i32 8
extern "C" int use_member_function() { return member_function({0, 3}); }

// O0-LABEL: define {{.*}} @use_member_function_second(
// O2-LABEL: define {{.*}} @use_member_function_second(
// O2: ret i32 8
extern "C" int use_member_function_second() { return member_function({3, 0}); }

static int enumeration(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    enum E { A = 3, B };
    enum class F : char { C = 7 };
    E e = B;
    F f = F::C;
    return (int)e * 100 + (int)f * 10 + v + (e == B ? 1000 : 0);
  }
  return -1;
}

// O0-LABEL: define {{.*}} @use_enumeration(
// O2-LABEL: define {{.*}} @use_enumeration(
// O2: ret i32 1472
extern "C" int use_enumeration() { return enumeration({2, 0}); }

static int in_match_arm(P p) {
  match (p) {
    case [0, int v] or [int v, 0] => {
      struct L {
        int m;
        int g() const { return m * 3; }
      };
      return L{v}.g();
    }
    case _ => return -1;
  }
}

// O0-LABEL: define {{.*}} @use_in_match_arm(
// O2-LABEL: define {{.*}} @use_in_match_arm(
// O2: ret i32 9
extern "C" int use_in_match_arm() { return in_match_arm({3, 0}); }

// ---- a name that is declared with a placeholder -----------------------------

static int h(int x) { return x + 100; }
static int h(long x) { return x + 200; }

static int different_types(Q q) {
  if (case [0, auto v] or [auto v, 0] = q)
    return sizeof(v) * 1000 + h(v);
  return -1;
}

// The first alternative binds the long member, the second the int one.
// O0-LABEL: define {{.*}} @use_different_types_first(
// O2-LABEL: define {{.*}} @use_different_types_first(
// O2: ret i32 8203
extern "C" int use_different_types_first() { return different_types({0, 3}); }

// O0-LABEL: define {{.*}} @use_different_types_second(
// O2-LABEL: define {{.*}} @use_different_types_second(
// O2: ret i32 4103
extern "C" int use_different_types_second() { return different_types({3, 0}); }

// O0-LABEL: define {{.*}} @use_different_types_none(
// O2-LABEL: define {{.*}} @use_different_types_none(
// O2: ret i32 -1
extern "C" int use_different_types_none() { return different_types({1, 1}); }

static int placeholder_reference(P p) {
  if (case [0, auto &&v] or [auto &&v, 0] = p) {
    v += 1;
    return v;
  }
  return -1;
}

// O0-LABEL: define {{.*}} @use_placeholder_reference(
// O2-LABEL: define {{.*}} @use_placeholder_reference(
// O2: ret i32 4
extern "C" int use_placeholder_reference() {
  return placeholder_reference({3, 0});
}
