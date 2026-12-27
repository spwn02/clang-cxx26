// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A variable that the body of an expansion statement uses is captured by the
// lambda that holds the statement. The expansion statement is in the body of
// the lambda, but its declaration is not the context of the lambda: the full
// expression at the end of the body did not finish the potential captures of
// the lambda, and the next full expression (or the end of the lambda)
// asserted. No diagnostic is expected anywhere in this file; each shape
// crashed the compiler.

// expected-no-diagnostics

int by_reference_and_nothing_after(int a) {
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) { s += a; }
  };
  l();
  return 0;
}

int by_reference_and_return(int a) {
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) { s += a; }
    return s;
  };
  return l();
}

int more_statements_after(int a) {
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) { s += v + a; }
    s += 1;
    return s;
  };
  return l();
}

int cast_to_void(int a) {
  auto l = [&] {
    template for (auto v : {1, 2}) { (void)a; }
    return 0;
  };
  return l();
}

int by_copy(int a) {
  auto l = [=] {
    template for (auto v : {1, 2}) { (void)a; }
    return 0;
  };
  return l();
}

int nested(int a) {
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) {
      template for (auto w : {1, 2}) { s += a; }
    }
    return s;
  };
  return l();
}

// A generic lambda: the call operator of its specialization has no parameter
// list left to be before, and the expansion statement is in a dependent
// context although the lambda is not.
int generic(int a, int b) {
  auto l = [&](auto) {
    int s = 0;
    template for (auto v : {a, b}) { s += v; }
    return s;
  };
  return l(0);
}

int generic_nested(int a, int b) {
  auto l = [&](auto) {
    int s = 0;
    template for (auto v : {a, b}) {
      template for (auto w : {a, b}) { s += w; }
    }
    return s;
  };
  return l(0);
}

template <class T> int in_template(T a) {
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) { s += a; }
    return s;
  };
  return l();
}
int use_in_template() { return in_template(3); }
