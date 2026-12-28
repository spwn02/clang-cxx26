// RUN: %clang_analyze_cc1 -std=c++20 -verify=expected %s \
// RUN:   -analyzer-checker=core,debug.ExprInspection
// RUN: %clang_analyze_cc1 -std=c++29 -verify=expected %s \
// RUN:   -analyzer-checker=core,debug.ExprInspection
// RUN: %clang_analyze_cc1 -std=c++20 -analyzer-checker=debug.DumpCFG %s 2>&1 \
// RUN:   | FileCheck %s

// A statement in the initializer of a variable that leaves it (a jump, a return
// in a statement expression, a do expression or an arm of a match) leaves no
// object: the variable's lifetime has not started, and its destructor does not
// run. The control flow graph had the call of the destructor on that path, and
// the analyzer reported the garbage that it reads.

int cond();
void clang_analyzer_warnIfReached();

struct D {
  int v;
  D(int v) : v(v) {}
  ~D() { cond_of(v + 1); } // no-warning
  static void cond_of(int);
  explicit operator bool() const { return v; }
};

// CHECK-LABEL: int jump(int k)
// CHECK:      [B3]
// CHECK-NEXT:   T: goto done;
int jump(int k) {
  {
    D d = ({ if (k) goto done; 1; });
    return d.v;
  }
done:
  return 2;
}

// CHECK-LABEL: int leave(int k)
// CHECK:      return [B2.1];
// CHECK-NOT:  ~D()
// CHECK:      [B3]
int leave(int k) {
  D d = ({ if (k) return 5; 1; });
  return d.v;
}

// What was declared before the variable is destroyed.
// CHECK-LABEL: int leave_after_another(int k)
// CHECK:      return [B2.1];
// CHECK-NEXT: [B3.3].~D() (Implicit destructor)
// CHECK-NEXT: Preds
int leave_after_another(int k) {
  D first(3);
  D d = ({ if (k) return 5; 1; });
  return d.v;
}

int in_conditions(int k) {
  if (D d = ({ if (k == 1) return 5; 1; }))
    ++k;
  while (D d = ({ if (k == 2) return 5; 1; }))
    if (cond())
      break;
  for (; D d = ({ if (k == 3) return 5; 1; });)
    if (cond())
      break;
  while (cond()) {
    D d = ({ if (k == 4) break; if (k == 5) continue; 1; });
    ++k;
  }
  for (D d = ({ if (k == 6) return 5; 1; }); cond();)
    ++k;
  clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
  return k;
}

#if __cplusplus > 202400L
int from_match(int k) {
  {
    D d = match (k) -> int { case 1 => 1; case 2 => return 4; case _ => goto done; };
    k = d.v;
  }
  clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
done:
  return k;
}
int from_do(int k) {
  {
    D d = do -> int { if (k == 1) goto done; if (k == 2) return 5; do_return 1; };
    k = d.v;
  }
  clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
done:
  return k;
}
#endif
