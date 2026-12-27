// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify -Wimplicit-fallthrough \
// RUN:   -Wunreachable-code -Wunreachable-code-fallthrough -Wuninitialized \
// RUN:   -Wconversion -Wsign-compare -Warray-bounds -Winteger-overflow \
// RUN:   -Wno-unused-variable %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is written
// once and transformed once for each candidate (and again, with the copies that
// it holds, for each candidate of the condition that holds it): each of those
// copies is the code of one place, and what is wrong with it is told once, at
// that place, however many copies there are and at whichever stage the
// diagnostic is made: while the code is parsed, in the lambda that a copy
// builds, in the analyses of the function body (fall-through, unreachable code,
// uninitialized variables), in the evaluation of an operation that overflows.
// The diagnostics of the three forms are the ones of the code written once: in
// the function, in a lambda that holds the handlers and in a lambda that the
// handler holds (each copy of which is another closure type and is analyzed).
// What is the same in each copy but the diagnostic (the text differs: another
// type) is told for each: see cxx29-case-condition-handler-duplicate-diagnostics.cpp.

struct P { int a, b; };
void g();

int fall_1_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        switch (v) { case 1: g(); case 2: g(); break; } return 1; // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
  }
  return 0;
}

int fall_1_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
        switch (v) { case 1: g(); case 2: g(); break; } return 1; // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
  }
  return 0;
  }; return l();
}

int fall_1_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        auto l2 = [&] { switch (v) { case 1: g(); case 2: g(); break; } return 1; }; return l2(); // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
  }
  return 0;
}

int fall_2_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        switch (v) { case 1: g(); case 2: g(); break; } return 1; // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
    }
  }
  return 0;
}

int fall_2_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        switch (v) { case 1: g(); case 2: g(); break; } return 1; // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
    }
  }
  return 0;
  }; return l();
}

int fall_2_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        auto l2 = [&] { switch (v) { case 1: g(); case 2: g(); break; } return 1; }; return l2(); // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
    }
  }
  return 0;
}

int fall_3_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        switch (v) { case 1: g(); case 2: g(); break; } return 1; // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
      }
    }
  }
  return 0;
}

int fall_3_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        switch (v) { case 1: g(); case 2: g(); break; } return 1; // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
      }
    }
  }
  return 0;
  }; return l();
}

int fall_3_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        auto l2 = [&] { switch (v) { case 1: g(); case 2: g(); break; } return 1; }; return l2(); // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
      }
    }
  }
  return 0;
}

int fallann_1_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        switch (v) { case 1: return 1; [[fallthrough]]; case 2: break; } return 2; // expected-warning {{fallthrough annotation in unreachable code}}
  }
  return 0;
}

int fallann_1_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
        switch (v) { case 1: return 1; [[fallthrough]]; case 2: break; } return 2; // expected-warning {{fallthrough annotation in unreachable code}}
  }
  return 0;
  }; return l();
}

int fallann_1_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        auto l2 = [&] { switch (v) { case 1: return 1; [[fallthrough]]; case 2: break; } return 2; }; return l2(); // expected-warning {{fallthrough annotation in unreachable code}}
  }
  return 0;
}

int fallann_2_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        switch (v) { case 1: return 1; [[fallthrough]]; case 2: break; } return 2; // expected-warning {{fallthrough annotation in unreachable code}}
    }
  }
  return 0;
}

int fallann_2_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        switch (v) { case 1: return 1; [[fallthrough]]; case 2: break; } return 2; // expected-warning {{fallthrough annotation in unreachable code}}
    }
  }
  return 0;
  }; return l();
}

int fallann_2_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        auto l2 = [&] { switch (v) { case 1: return 1; [[fallthrough]]; case 2: break; } return 2; }; return l2(); // expected-warning {{fallthrough annotation in unreachable code}}
    }
  }
  return 0;
}

int fallann_3_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        switch (v) { case 1: return 1; [[fallthrough]]; case 2: break; } return 2; // expected-warning {{fallthrough annotation in unreachable code}}
      }
    }
  }
  return 0;
}

int fallann_3_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        switch (v) { case 1: return 1; [[fallthrough]]; case 2: break; } return 2; // expected-warning {{fallthrough annotation in unreachable code}}
      }
    }
  }
  return 0;
  }; return l();
}

int fallann_3_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        auto l2 = [&] { switch (v) { case 1: return 1; [[fallthrough]]; case 2: break; } return 2; }; return l2(); // expected-warning {{fallthrough annotation in unreachable code}}
      }
    }
  }
  return 0;
}

int unreach_1_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        return 1; g(); // expected-warning {{code will never be executed}}
  }
  return 0;
}

int unreach_1_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
        return 1; g(); // expected-warning {{code will never be executed}}
  }
  return 0;
  }; return l();
}

int unreach_1_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        auto l2 = [&] { return 1; g(); }; return l2(); // expected-warning {{code will never be executed}}
  }
  return 0;
}

int unreach_2_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        return 1; g(); // expected-warning {{code will never be executed}}
    }
  }
  return 0;
}

int unreach_2_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        return 1; g(); // expected-warning {{code will never be executed}}
    }
  }
  return 0;
  }; return l();
}

int unreach_2_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        auto l2 = [&] { return 1; g(); }; return l2(); // expected-warning {{code will never be executed}}
    }
  }
  return 0;
}

int unreach_3_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        return 1; g(); // expected-warning {{code will never be executed}}
      }
    }
  }
  return 0;
}

int unreach_3_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        return 1; g(); // expected-warning {{code will never be executed}}
      }
    }
  }
  return 0;
  }; return l();
}

int unreach_3_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        auto l2 = [&] { return 1; g(); }; return l2(); // expected-warning {{code will never be executed}}
      }
    }
  }
  return 0;
}

int uninit_1_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        int x; return x; // expected-warning {{variable 'x' is uninitialized when used here}} expected-note {{initialize the variable 'x' to silence this warning}}
  }
  return 0;
}

int uninit_1_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
        int x; return x; // expected-warning {{variable 'x' is uninitialized when used here}} expected-note {{initialize the variable 'x' to silence this warning}}
  }
  return 0;
  }; return l();
}

int uninit_1_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        auto l2 = [&] { int x; return x; }; return l2(); // expected-warning {{variable 'x' is uninitialized when used here}} expected-note {{initialize the variable 'x' to silence this warning}}
  }
  return 0;
}

int uninit_2_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        int x; return x; // expected-warning {{variable 'x' is uninitialized when used here}} expected-note {{initialize the variable 'x' to silence this warning}}
    }
  }
  return 0;
}

int uninit_2_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        int x; return x; // expected-warning {{variable 'x' is uninitialized when used here}} expected-note {{initialize the variable 'x' to silence this warning}}
    }
  }
  return 0;
  }; return l();
}

int uninit_2_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        auto l2 = [&] { int x; return x; }; return l2(); // expected-warning {{variable 'x' is uninitialized when used here}} expected-note {{initialize the variable 'x' to silence this warning}}
    }
  }
  return 0;
}

int uninit_3_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        int x; return x; // expected-warning {{variable 'x' is uninitialized when used here}} expected-note {{initialize the variable 'x' to silence this warning}}
      }
    }
  }
  return 0;
}

int uninit_3_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        int x; return x; // expected-warning {{variable 'x' is uninitialized when used here}} expected-note {{initialize the variable 'x' to silence this warning}}
      }
    }
  }
  return 0;
  }; return l();
}

int uninit_3_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        auto l2 = [&] { int x; return x; }; return l2(); // expected-warning {{variable 'x' is uninitialized when used here}} expected-note {{initialize the variable 'x' to silence this warning}}
      }
    }
  }
  return 0;
}

int intovf_1_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        return 2147483647 + 1; // expected-warning {{overflow in expression; result is -2'147'483'648 with type 'int'}}
  }
  return 0;
}

int intovf_1_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
        return 2147483647 + 1; // expected-warning {{overflow in expression; result is -2'147'483'648 with type 'int'}}
  }
  return 0;
  }; return l();
}

int intovf_1_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        auto l2 = [&] { return 2147483647 + 1; }; return l2(); // expected-warning {{overflow in expression; result is -2'147'483'648 with type 'int'}}
  }
  return 0;
}

int intovf_2_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        return 2147483647 + 1; // expected-warning {{overflow in expression; result is -2'147'483'648 with type 'int'}}
    }
  }
  return 0;
}

int intovf_2_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        return 2147483647 + 1; // expected-warning {{overflow in expression; result is -2'147'483'648 with type 'int'}}
    }
  }
  return 0;
  }; return l();
}

int intovf_2_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        auto l2 = [&] { return 2147483647 + 1; }; return l2(); // expected-warning {{overflow in expression; result is -2'147'483'648 with type 'int'}}
    }
  }
  return 0;
}

int intovf_3_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        return 2147483647 + 1; // expected-warning {{overflow in expression; result is -2'147'483'648 with type 'int'}}
      }
    }
  }
  return 0;
}

int intovf_3_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        return 2147483647 + 1; // expected-warning {{overflow in expression; result is -2'147'483'648 with type 'int'}}
      }
    }
  }
  return 0;
  }; return l();
}

int intovf_3_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        auto l2 = [&] { return 2147483647 + 1; }; return l2(); // expected-warning {{overflow in expression; result is -2'147'483'648 with type 'int'}}
      }
    }
  }
  return 0;
}

int unused_1_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        v + 1; return 1; // expected-warning {{expression result unused}}
  }
  return 0;
}

int unused_1_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
        v + 1; return 1; // expected-warning {{expression result unused}}
  }
  return 0;
  }; return l();
}

int unused_1_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        auto l2 = [&] { v + 1; return 1; }; return l2(); // expected-warning {{expression result unused}}
  }
  return 0;
}

int unused_2_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        v + 1; return 1; // expected-warning {{expression result unused}}
    }
  }
  return 0;
}

int unused_2_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        v + 1; return 1; // expected-warning {{expression result unused}}
    }
  }
  return 0;
  }; return l();
}

int unused_2_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        auto l2 = [&] { v + 1; return 1; }; return l2(); // expected-warning {{expression result unused}}
    }
  }
  return 0;
}

int unused_3_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        v + 1; return 1; // expected-warning {{expression result unused}}
      }
    }
  }
  return 0;
}

int unused_3_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        v + 1; return 1; // expected-warning {{expression result unused}}
      }
    }
  }
  return 0;
  }; return l();
}

int unused_3_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        auto l2 = [&] { v + 1; return 1; }; return l2(); // expected-warning {{expression result unused}}
      }
    }
  }
  return 0;
}

int signcmp_1_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        unsigned u = 1; return (int)(v < u); // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
  }
  return 0;
}

int signcmp_1_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
        unsigned u = 1; return (int)(v < u); // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
  }
  return 0;
  }; return l();
}

int signcmp_1_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        auto l2 = [&] { unsigned u = 1; return (int)(v < u); }; return l2(); // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
  }
  return 0;
}

int signcmp_2_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        unsigned u = 1; return (int)(v < u); // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
    }
  }
  return 0;
}

int signcmp_2_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        unsigned u = 1; return (int)(v < u); // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
    }
  }
  return 0;
  }; return l();
}

int signcmp_2_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        auto l2 = [&] { unsigned u = 1; return (int)(v < u); }; return l2(); // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
    }
  }
  return 0;
}

int signcmp_3_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        unsigned u = 1; return (int)(v < u); // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
      }
    }
  }
  return 0;
}

int signcmp_3_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        unsigned u = 1; return (int)(v < u); // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
      }
    }
  }
  return 0;
  }; return l();
}

int signcmp_3_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        auto l2 = [&] { unsigned u = 1; return (int)(v < u); }; return l2(); // expected-warning {{comparison of integers of different signs: 'int' and 'unsigned int'}}
      }
    }
  }
  return 0;
}

int constconv_1_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        char c = 300; return (int)c; // expected-warning {{implicit conversion from 'int' to 'char' changes value from 300 to 44}}
  }
  return 0;
}

int constconv_1_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
        char c = 300; return (int)c; // expected-warning {{implicit conversion from 'int' to 'char' changes value from 300 to 44}}
  }
  return 0;
  }; return l();
}

int constconv_1_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        auto l2 = [&] { char c = 300; return (int)c; }; return l2(); // expected-warning {{implicit conversion from 'int' to 'char' changes value from 300 to 44}}
  }
  return 0;
}

int constconv_2_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        char c = 300; return (int)c; // expected-warning {{implicit conversion from 'int' to 'char' changes value from 300 to 44}}
    }
  }
  return 0;
}

int constconv_2_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        char c = 300; return (int)c; // expected-warning {{implicit conversion from 'int' to 'char' changes value from 300 to 44}}
    }
  }
  return 0;
  }; return l();
}

int constconv_2_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        auto l2 = [&] { char c = 300; return (int)c; }; return l2(); // expected-warning {{implicit conversion from 'int' to 'char' changes value from 300 to 44}}
    }
  }
  return 0;
}

int constconv_3_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        char c = 300; return (int)c; // expected-warning {{implicit conversion from 'int' to 'char' changes value from 300 to 44}}
      }
    }
  }
  return 0;
}

int constconv_3_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        char c = 300; return (int)c; // expected-warning {{implicit conversion from 'int' to 'char' changes value from 300 to 44}}
      }
    }
  }
  return 0;
  }; return l();
}

int constconv_3_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        auto l2 = [&] { char c = 300; return (int)c; }; return l2(); // expected-warning {{implicit conversion from 'int' to 'char' changes value from 300 to 44}}
      }
    }
  }
  return 0;
}

int arrbnd_1_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        int a[2]; return a[5]; // expected-warning {{array index 5 is past the end of the array (that has type 'int[2]')}} expected-note {{array 'a' declared here}}
  }
  return 0;
}

int arrbnd_1_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
        int a[2]; return a[5]; // expected-warning {{array index 5 is past the end of the array (that has type 'int[2]')}} expected-note {{array 'a' declared here}}
  }
  return 0;
  }; return l();
}

int arrbnd_1_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
        auto l2 = [&] { int a[2]; return a[5]; }; return l2(); // expected-warning {{array index 5 is past the end of the array (that has type 'int[2]')}} expected-note {{array 'a' declared here}}
  }
  return 0;
}

int arrbnd_2_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        int a[2]; return a[5]; // expected-warning {{array index 5 is past the end of the array (that has type 'int[2]')}} expected-note {{array 'a' declared here}}
    }
  }
  return 0;
}

int arrbnd_2_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        int a[2]; return a[5]; // expected-warning {{array index 5 is past the end of the array (that has type 'int[2]')}} expected-note {{array 'a' declared here}}
    }
  }
  return 0;
  }; return l();
}

int arrbnd_2_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
        auto l2 = [&] { int a[2]; return a[5]; }; return l2(); // expected-warning {{array index 5 is past the end of the array (that has type 'int[2]')}} expected-note {{array 'a' declared here}}
    }
  }
  return 0;
}

int arrbnd_3_fn(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        int a[2]; return a[5]; // expected-warning {{array index 5 is past the end of the array (that has type 'int[2]')}} expected-note {{array 'a' declared here}}
      }
    }
  }
  return 0;
}

int arrbnd_3_lam(P p) {
  auto l = [&] {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        int a[2]; return a[5]; // expected-warning {{array index 5 is past the end of the array (that has type 'int[2]')}} expected-note {{array 'a' declared here}}
      }
    }
  }
  return 0;
  }; return l();
}

int arrbnd_3_lamin(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = p) {
      if (case [2, int z] or [int z, 2] = p) {
        auto l2 = [&] { int a[2]; return a[5]; }; return l2(); // expected-warning {{array index 5 is past the end of the array (that has type 'int[2]')}} expected-note {{array 'a' declared here}}
      }
    }
  }
  return 0;
}

