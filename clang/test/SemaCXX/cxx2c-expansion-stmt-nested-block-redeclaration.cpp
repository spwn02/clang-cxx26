// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// [basic.scope.block]: a name that is declared in the outermost block of the
// body of an expansion statement is not declared again there, but a block
// nested in the body declares it anew. The declarations of the body are in the
// context of the statement, which is not a function, and a nested block was
// taken for the block of the first declaration (error: redefinition of 'a').

void nested_block() {
  template for (auto v : {1}) {
    int a = 77;
    {
      int a = v;
    }
  }
}

void deeper(int (&arr)[2]) {
  template for (auto v : arr) {
    int a = 77;
    {
      {
        int a = v;
        (void)a;
      }
    }
    (void)a;
  }
}

void in_control_statements() {
  template for (auto v : {1, 2}) {
    int a = 77;
    if (v) {
      int a = v;
      (void)a;
    }
    for (;;) {
      int a = v;
      (void)a;
      break;
    }
    while (v) {
      int a = v;
      (void)a;
      break;
    }
    switch (v) {
    case 1: {
      int a = v;
      (void)a;
    } break;
    default:
      break;
    }
    (void)a;
  }
}

// The name of the declaration in the heading is declared anew by a nested block.
void heading_hidden() {
  template for (auto v : {1}) {
    int w = 2;
    {
      int v = 3;
      (void)v;
    }
    (void)w;
  }
}

void init_statement_hidden() {
  template for (int i = 0; auto v : {1}) {
    {
      int i = 5;
      (void)i;
    }
    (void)i;
  }
}

void condition_and_nested_block(int (&arr)[1]) {
  template for (auto v : arr) {
    if (int a = v) {
      {
        int a = 77;
        (void)a;
      }
    }
  }
}

template <class T> void in_a_template() {
  template for (auto v : {T(1)}) {
    int a = 77;
    {
      int a = v;
      (void)a;
    }
    (void)a;
  }
}
template void in_a_template<int>();

// An expansion statement in an expansion statement, and a lambda in the body.
void nested_expansion() {
  template for (auto v : {1}) {
    int a = 77;
    template for (auto w : {2}) {
      int a = w;
      {
        int a = v;
        (void)a;
      }
      (void)a;
    }
    auto f = [&] {
      int a = 5;
      {
        int a = 6;
        (void)a;
      }
      return a;
    };
    (void)f;
    (void)a;
  }
}

// The same names in the same block are still redefinitions.
void redefinitions() {
  template for (auto v : {1}) {
    int a = 77; // expected-note {{previous definition is here}}
    int a = v;  // expected-error {{redefinition of 'a'}}
  }
}

void redefine_heading(int (&arr)[1]) {
  template for (auto v : arr) { // expected-note {{previous definition is here}}
    int v = 2;                  // expected-error {{redefinition of 'v'}}
  }
}

void redefine_condition(int (&arr)[1]) {
  template for (auto v : arr) {
    if (int a = v) { // expected-note {{previous definition is here}}
      int a = 77;    // expected-error {{redefinition of 'a'}}
    }
  }
}

void redefine_after_nested_block() {
  template for (auto v : {1}) {
    {
      int a = v;
      (void)a;
    }
    int a = 1; // expected-note {{previous definition is here}}
    int a = 2; // expected-error {{redefinition of 'a'}}
  }
}
