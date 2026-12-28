// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -Wimplicit-fallthrough -Wunreachable-code-fallthrough %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -Wimplicit-fallthrough -Wunreachable-code-fallthrough %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -Wimplicit-fallthrough -Wunreachable-code-fallthrough -DMISPLACED %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -Wimplicit-fallthrough -Wunreachable-code-fallthrough -DMISPLACED %s

// An annotation that does not depend on the element is one statement that all
// of the instantiations share; the analysis asserted when it met it again.
void use(int);

#ifndef MISPLACED
int annotated(int a) {
  int s = 0;
  template for (auto v : {a, a, a}) {
    switch (a) {
    case 1:
      use(v);
      [[fallthrough]];
    case 2:
      s += 2;
      [[fallthrough]];
    case 3:
      s += 3; // no warning
    }
  }
  return s;
}

int annotated_once(int a) {
  template for (auto v : {1, 2}) {
    switch (a) {
    case 1:
      use(v);
      [[fallthrough]];
    case 2:
      use(2);
    case 3: // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
      use(3);
    }
  }
  return 0;
}

int annotated_unreachable(int a) {
  template for (auto v : {1, 2}) {
    switch (a) {
    case 1:
      use(v);
      return 1;
      [[fallthrough]]; // expected-warning {{fallthrough annotation in unreachable code}}
    case 2:
      use(2);
    }
  }
  return 0;
}

int annotated_nested(int a) {
  template for (auto v : {1, 2}) {
    template for (auto w : {3, 4}) {
      switch (a) {
      case 1:
        use(v + w);
        [[fallthrough]];
      default:
        use(2);
      }
    }
  }
  return 0;
}

template <class T> int annotated_in_template(T a) {
  template for (auto v : {1, 2}) {
    switch (a) {
    case 1:
      use(v);
      [[fallthrough]];
    case 2:
      use(2);
    }
  }
  return 0;
}
int use_annotated_in_template = annotated_in_template(1);
#else
// Told once, though each of the instantiations has it.
void misplaced(int a) {
  template for (auto v : {1, 2}) {
    switch (a) {
    case 1:
      use(v);
      [[fallthrough]]; // expected-error {{fallthrough annotation does not directly precede switch label}}
    }
  }
}
#endif
