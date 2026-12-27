// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wimplicit-fallthrough -DIN_IF -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wimplicit-fallthrough -DTHREE_CANDIDATES -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wimplicit-fallthrough -DIN_ARM -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wimplicit-fallthrough -DIN_WHILE -verify %s

// P2688R6 [stmt.pre]: an annotation of the handler of an expanded case
// condition that no label follows is wrong (the control flow analysis does not
// say anything about the code that follows an error, so each of the cases is
// compiled on its own), and it is said once, however many copies of the
// handler the expansion makes.

struct P { int a, b; };

// An annotation that is where it belongs, in the handler of the same copies
// (it is analyzed before the function with the error is parsed).
int annotated(P p, int k) {
  if (case [0, int v] or [int v, 0] = p) {
    switch (k) {
    case 1:
      ++v;
      [[fallthrough]];
    case 2:
      return v;
    default:
      return 0;
    }
  }
  return -1;
}

#ifdef IN_IF
int in_if(P p, int k) {
  if (case [0, int v] or [int v, 0] = p) {
    switch (k) {
    case 1:
      [[fallthrough]]; // expected-error {{fallthrough annotation does not directly precede switch label}}
      ++v;
      return v;
    default:
      return 0;
    }
  }
  return -1;
}
#endif

#ifdef THREE_CANDIDATES
int three_candidates(P p, int k) {
  if (case [0, int v] or [int v, 0] or [3, int v] = p) {
    switch (k) {
    case 1:
      [[fallthrough]]; // expected-error {{fallthrough annotation does not directly precede switch label}}
      ++v;
      return v;
    default:
      return 0;
    }
  }
  return -1;
}
#endif

#ifdef IN_ARM
int in_arm(P p, int k) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => do {
      switch (k) {
      case 1:
        [[fallthrough]]; // expected-error {{fallthrough annotation does not directly precede switch label}}
        ++v;
        do_return v;
      default:
        do_return 0;
      }
    };
    case _ => -1;
  };
}
#endif

#ifdef IN_WHILE
int in_while(P p, int k) {
  while (case [0, int v] or [int v, 0] = p) {
    switch (k) {
    case 1:
      [[fallthrough]]; // expected-error {{fallthrough annotation does not directly precede switch label}}
      ++v;
      return v;
    default:
      return 0;
    }
  }
  return -1;
}
#endif
