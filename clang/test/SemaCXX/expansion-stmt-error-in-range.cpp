// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// After an error in the range, the variable of the statement had no type, and
// a use of it in the body crashed.

void size_of_variable() {
  template for (auto x : missing) { // expected-error {{use of undeclared identifier 'missing'}}
    (void)sizeof(x);
  }
}

template <class T> void in_template() {
  template for (auto x : missing) { // expected-error {{use of undeclared identifier 'missing'}}
    T copy = x;
    (void)sizeof(x);
  }
}
template void in_template<int>();

void in_lambda() {
  auto l = [](auto) {
    template for (const auto &x : missing) { // expected-error {{use of undeclared identifier 'missing'}}
      char size[sizeof(x)];
    }
  };
  l(0);
}

union U { int a; float b; };
void not_destructurable(U u) {
  template for (auto x : u) { // expected-error-re {{{{.*}}}}
    (void)sizeof(x);
  }
}

// The code after it is still checked.
int after() { return also_missing; } // expected-error {{use of undeclared identifier 'also_missing'}}
