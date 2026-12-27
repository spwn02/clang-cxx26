// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wimplicit-fallthrough -Wunreachable-code-fallthrough -verify %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is transformed
// once for every candidate. The statements of the copies are nodes of their own
// (the code that the control flow analyses look at holds each statement once):
// a fallthrough annotation in a handler used to be the same node in every copy,
// and the analysis asserted when it came to the second ("Found" in
// FallthroughMapper::markFallthroughVisited).

struct P { int a, b; };

// A switch in the handler.
int in_if(P p, int k) {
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

int clang_spelling(P p, int k) {
  if (case [0, int v] or [int v, 0] = p) {
    switch (k) {
    case 1:
      ++v;
      [[clang::fallthrough]];
    case 2:
      return v;
    default:
      return 0;
    }
  }
  return -1;
}

int gnu_spelling(P p, int k) {
  if (case [0, int v] or [int v, 0] = p) {
    switch (k) {
    case 1:
      ++v;
      __attribute__((fallthrough));
    case 2:
      return v;
    default:
      return 0;
    }
  }
  return -1;
}

int three_candidates(P p, int k) {
  if (case [0, int v] or [int v, 0] or [3, int v] = p) {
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

int in_while(P p, int k) {
  while (case [0, int v] or [int v, 0] = p) {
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

int in_for(P p, int k) {
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    switch (k) {
    case 1:
      ++v;
      [[fallthrough]];
    case 2:
      return v + i;
    default:
      return 0;
    }
  }
  return -1;
}

// A switch in the body of the do-expression that is an arm of a match.
int in_arm(P p, int k) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => do {
      switch (k) {
      case 1:
        ++v;
        [[fallthrough]];
      case 2:
        do_return v;
      default:
        do_return 0;
      }
    };
    case _ => -1;
  };
}

// What the control flow analysis finds in the handler is found for each copy
// (the copies are the code of the handler written once for each candidate, see
// cxx29-case-condition-copy-diagnostics-once.cpp): an annotation that nothing
// reaches is warned about once, for the place that it is written at.
int unreachable_annotation(P p, int k) {
  if (case [0, int v] or [int v, 0] = p) {
    switch (k) {
    case 1:
      return v;
      [[fallthrough]]; // expected-warning {{fallthrough annotation in unreachable code}}
    default:
      return 0;
    }
  }
  return -1;
}
