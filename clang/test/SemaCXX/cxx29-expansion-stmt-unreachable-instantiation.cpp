// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -Wunreachable-code %s

// An expansion statement ('template for') repeats its body once for each
// element of the range. When the body leaves the statement (a return, a break
// or a goto in it), the instantiations for the elements after the first are
// never reached, and the warning that they are dead code pointed at the range
// of the statement. The repeated body is not code that was written to be dead:
// what is dead inside of it is told once, for the instantiation that runs.

struct Pair {
  int a, b;
};

int body_returns(Pair p) {
  template for (auto v : p) {
    return v;
  }
  return 0;
}

int both_branches_return(Pair p) {
  template for (auto v : p) {
    if (v > 0)
      return v;
    else
      return -v;
  }
  return 0;
}

void body_breaks(Pair p, int x) {
  template for (auto v : p) {
    x += v;
    break;
  }
}

int range_is_an_array(int (&arr)[3]) {
  template for (auto v : arr) {
    return v;
  }
  return 0;
}

int range_is_an_initializer_list(int a) {
  template for (auto v : {a, a, a}) {
    return v;
  }
  return 0;
}

// Code in the body that nothing reaches is told.
int dead_code_in_the_body(Pair p) {
  template for (auto v : p) {
    return v;
    p.a += 1; // expected-warning {{code will never be executed}}
  }
  return 0;
}

// The statement itself is dead.
int dead_statement(Pair p) {
  return 0;
  template for (auto v : p) { // expected-warning {{code will never be executed}}
    p.a += v;
  }
  return 1;
}
