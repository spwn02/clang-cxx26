// RUN: %clang_cc1 -std=c++29 -emit-llvm -o /dev/null -Wmisleading-indentation -Werror=misleading-indentation -verify %s

// A warning that -Werror made an error is not an error that code cannot be
// generated after: the expansion statement that has it stays valid, as it is
// when the warning is a warning. It was marked invalid, the generic lambda
// that holds it was instantiated as an invalid function without a diagnostic,
// the call of the lambda was an expression with errors, and the code generator
// was handed it ("cannot compile this scalar expression yet").
//
// The same for the body that is not a compound statement, which is an error
// by default that does not prevent compilation.

int misleading_indentation_in_body(int a, int b) {
  auto l = [&](auto) {
    int s = 0;
    template for (auto v : {a, b}) {
      if (v) // expected-note {{previous statement is here}}
        s += 1;
        s += 2; // expected-error {{misleading indentation; statement is not part of the previous 'if'}}
    }
    return s;
  };
  return l(0);
}

int non_compound_body(int a, int b) {
  auto l = [&](auto) {
    int s = 0;
    template for (auto v : {a, b}) s += v; // expected-error {{body of an expansion statement should be a compound-statement}}
    return s;
  };
  return l(0);
}

// An error that prevents compilation still makes the statement invalid, and
// nothing is generated for the call.
int undeclared_in_body(int a, int b) {
  auto l = [&](auto) {
    int s = 0;
    template for (auto v : {a, b}) {
      s += v + undeclared_name; // expected-error {{use of undeclared identifier 'undeclared_name'}}
    }
    return s;
  };
  return l(0);
}
