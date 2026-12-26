// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A statement in the handler of an expanded case condition that was expanded
// where it is written (see cxx29-case-condition-nested-handler-statement-parts)
// is back in what was written when the handler is transformed, also where the
// code around it has errors: a typo that is corrected, an expression that is
// not complete, a declaration that is not.

struct P { int a, b; };
int id(int x, int y) { return x + y; }

int typo_after_statement(P p, P q) {
  if (case [0, int value] or [int value, 0] = p) { // expected-note 3 {{'value' declared here}}
    if (case [1, int w] or [int w, 1] = q) { return value + w; }
    else if (case [2, int w] or [int w, 2] = q) { return valu + w + 10; } // expected-error {{use of undeclared identifier 'valu'; did you mean 'value'?}}
    int k = id([&] { if (case [3, int z] or [int z, 3] = q) return z; return 0; }(), valu); // expected-error {{use of undeclared identifier 'valu'; did you mean 'value'?}}
    auto g = [&](P r) { if (case [1, int w] or [int w, 1] = r) return w + valu; return -4; }; // expected-error {{use of undeclared identifier 'valu'; did you mean 'value'?}}
    return k + g(q);
  }
  return -1;
}

int typo_in_condition(P p, P q) {
  if (case [0, int value] or [int value, 0] = p) { // expected-note 2 {{'value' declared here}}
    if (case [1, int w] or [int w, 1] = [&] { if (case [3, int z] or [int z, 3] = q) return P{z, valu}; return P{9, 9}; }()) { // expected-error {{use of undeclared identifier 'valu'; did you mean 'value'?}}
      return value + w;
    } else while (case [2, int w] or [int w, 2] = q) { return w + valu; } // expected-error {{use of undeclared identifier 'valu'; did you mean 'value'?}}
    return -2;
  }
  return -1;
}

int incomplete_declaration_after_statement(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) { return v + w; }
    else if (case [2, int w] or [int w, 2] = q) { return v + w + 10; }
    int = ; // expected-error {{expected unqualified-id}}
    return -2;
  }
  return -1;
}

int incomplete_condition_in_else(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) { return v + w; }
    else if (case [2, int w] or [int w, 2] = ) { return v + w + 10; } // expected-error {{expected expression}} expected-error {{use of undeclared identifier 'w'}}
    return -2;
  }
  return -1;
}

int unknown_type_in_init_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (auto l = [](P r) { Unknown u; if (case [1, int w] or [int w, 1] = r) return w; return -5; }; // expected-error {{unknown type name 'Unknown'}}
        case [3, int z] or [int z, 3] = q) {
      return v + z + l(q);
    }
    return -2;
  }
  return -1;
}
