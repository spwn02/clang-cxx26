// RUN: %clang_analyze_cc1 -std=c++29 -analyzer-checker=core -analyzer-output=text -verify %s
// RUN: %clang_analyze_cc1 -std=c++29 -analyzer-checker=core -analyzer-output=text -analyzer-config eagerly-assume=false -DLAZY -verify %s

// The path of a report goes through the branch of a guard that is a pointer:
// it has no terminator condition, and the analyzer asserted.
int nextArm(int x, int *q) {
  return match (x) -> int {
    case 0 if (q) => 1; // expected-note {{Assuming pointer value is null}}
    case _ => *q; // expected-warning {{Dereference of null pointer}} expected-note {{Dereference of null pointer}}
  };
}

int sameArm(int x, int *q) {
  return match (x) -> int {
#ifdef LAZY
    case 0 if (!q) => *q; // expected-note {{Assuming pointer value is null}} expected-warning {{Dereference of null pointer}} expected-note {{Dereference of null pointer}}
#else
    case 0 if (!q) => *q; // expected-note {{Assuming 'q' is null}} expected-warning {{Dereference of null pointer}} expected-note {{Dereference of null pointer}}
#endif
    case _ => 0;
  };
}

int guarded(int x, int *q) {
  return match (x) -> int { case 0 if (q) => *q; case _ => 0; };
}
