// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wunused-value -Wunused-comparison -Wself-assign -Wsign-compare -Wparentheses -Wstring-compare -Wliteral-conversion -Wshift-count-overflow -Wdivision-by-zero -Wfor-loop-analysis -Wno-unused-variable -Warray-compare -Wno-array-compare-cxx26 -verify %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is written
// once, parsed once, and transformed once for every candidate. What the
// compiler tells about the code is told once, for the place that it is written
// at: the transformation of a copy told it again (a handler of two candidates
// got each of these three times, one of three got four, and an inner handler,
// that the copies of the outer one copied again, got them geometrically). A
// diagnostic that is not the same for each copy (the type of a variable that
// the candidates deduce differently) is told for each of them.

struct P { int a, b; };

void expressions(P p, unsigned u, int k) {
  if (case [0, int v] or [int v, 0] = p) {
    v + 1; // expected-warning {{expression result unused}}
    v == 2; // expected-warning {{equality comparison result unused}} expected-note {{use '=' to turn this equality comparison into an assignment}}
    v = v; // expected-warning {{explicitly assigning value of variable of type 'int' to itself}}
    if (v < u) {} // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
    if (k = 1) {} // expected-warning {{using the result of an assignment as a condition without parentheses}} expected-note {{use '==' to turn this assignment into an equality comparison}} expected-note {{place parentheses around the assignment to silence this warning}}
    int c = 1.5; // expected-warning {{implicit conversion from 'double' to 'int' changes value from 1.5 to 1}}
    int sh = 1 << 40; // expected-warning {{shift count >= width of type}}
    int dz = k / 0; // expected-warning {{division by zero is undefined}}
  }
}

void three_candidates(P p) {
  if (case [0, int v] or [int v, 0] or [3, int v] = p) {
    v + 1; // expected-warning {{expression result unused}}
  }
}

void in_while(P p) {
  while (case [0, int v] or [int v, 0] = p) {
    v + 1; // expected-warning {{expression result unused}}
    break;
  }
}

void in_for(P p) {
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    v + 2; // expected-warning {{expression result unused}}
    break;
  }
}

// The rest of the condition.
void in_continuation(P p, unsigned u) {
  if (case [0, int v] or [int v, 0] = p and v < u) // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
    return;
}

// The handlers of an arm of a match.
int in_arm(P p) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => do {
      v + 1; // expected-warning {{expression result unused}}
      do_return v;
    };
    case _ => -1;
  };
}

// The analysis of a loop that is written in the handler.
void for_loop_analysis(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    for (int i = 0; i < 10; ++i) { // expected-note {{incremented here}}
      ++i; // expected-warning {{variable 'i' is incremented both in the loop header and in the loop body}}
    }
  }
}

void for_loop_analysis_in_for(P p) {
  for (int k = 0; case [0, int v] or [int v, 0] = p; ++k) {
    for (int i = 0; i < 10; ++i) { // expected-note {{incremented here}}
      ++i; // expected-warning {{variable 'i' is incremented both in the loop header and in the loop body}}
    }
    break;
  }
}

// Handlers that the handlers copy.
void nested(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [0, int w] or [int w, 0] = q) {
      v + w; // expected-warning {{expression result unused}}
    }
  }
}

void nested_three(P p, P q, P r) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [0, int w] or [int w, 0] = q) {
      if (case [0, int x] or [int x, 0] = r) {
        v + w + x; // expected-warning {{expression result unused}}
      }
    }
  }
}

// A template: the definition, and each instantiation, tell what is told for it.
template <class T> void in_template(P p, T t) {
  if (case [0, int v] or [int v, 0] = p) {
    v + 1; // expected-warning 3 {{expression result unused}}
    t + 1; // expected-warning 2 {{expression result unused}}
  }
}
void instantiate() {
  in_template(P{0, 1}, 1); // expected-note {{in instantiation of function template specialization 'in_template<int>' requested here}}
  in_template(P{0, 1}, 2.0); // expected-note {{in instantiation of function template specialization 'in_template<double>' requested here}}
}

// A jump out of a lambda in a handler is wrong once.
int goto_in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [&] {
      goto out; // expected-error {{cannot jump from this goto statement to its label}}
      int z = v; // expected-note {{jump bypasses variable initialization}}
    out:
      return z;
    }();
  return 0;
}

// What differs for the copies is told for each of them: the type that the
// alternatives deduce.
struct Q { int a; long b; };
void differs(Q q) {
  if (case [int v, 0] or [0, long v] = q) {
    int *p = v; // expected-error {{cannot initialize a variable of type 'int *' with an lvalue of type 'int'}} expected-error {{cannot initialize a variable of type 'int *' with an lvalue of type 'long'}}
  }
}
