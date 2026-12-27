// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t | FileCheck %s

// Nested expansion statements in the body of a lambda that capture variables of
// the function around it.
//
// (1) The copies of the pattern of an inner expansion statement that an outer
// one makes are code in a context that is dependent (the context of the
// expansion statement), and the use of a captured structured binding in them
// is recorded as a potential capture, to be worked out where the full
// expression ends. The end of the full expression was skipped for the code that
// is made while an expansion statement is synthesized, and the next
// full-expression of the lambda (the 'return', in a context that is not
// dependent) asserted that the context was dependent.
// (2) The call operator of a generic lambda with a trailing return type that is
// instantiated has no enclosing function on the stack of scopes (the function
// around it is not being parsed), and the search for the lambda that is ready to
// capture asserted that the context of a lambda that is the outermost scope is
// a hidden one.

struct P { int a, b; };
extern "C" int printf(const char *, ...);

int doubly_nested_by_reference() {
  auto [x, y] = P{1, 2};
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) {
      template for (auto w : {1, 2}) { s += x; }
    }
    return s;
  };
  return l();
}
int triply_nested() {
  auto [x, y] = P{1, 2};
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) {
      template for (auto w : {1, 2}) {
        template for (auto u : {1, 2}) { s += x + y; }
      }
    }
    return s;
  };
  return l();
}
int doubly_nested_by_copy() {
  auto [x, y] = P{1, 2};
  auto l = [=] {
    int s = 0;
    template for (auto v : {1, 2}) {
      template for (auto w : {1, 2}) { s += y; }
    }
    return s;
  };
  return l();
}
int statement_after_the_inner_one() {
  auto [x, y] = P{1, 2};
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) {
      template for (auto w : {1, 2}) { s += x; }
      s += 1;
    }
    s += 10;
    return s;
  };
  return l();
}
int ordinary_variable() {
  int a = 3;
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) {
      template for (auto w : {1, 2}) { s += a; }
    }
    return s;
  };
  return l();
}

// A generic lambda with a trailing return type, in a function template and in
// a member of a class template, with the expansion statements nested in it.
template <class T> long generic_in_function_template(T a) {
  auto l = [&](auto) -> int {
    long s = 0;
    template for (auto v : {1, 2}) {
      template for (auto w : {10, 20}) { s += a; }
    }
    return s;
  };
  return l(0);
}
template <class T> struct Holder {
  T base;
  long member() {
    auto l = [this](auto k) -> long {
      long s = 0;
      template for (auto v : {1, 2}) {
        template for (auto w : {10, 20}) { s += base + k + v * w; }
      }
      return s;
    };
    return l(1);
  }
};

int main() {
  // 4 uses of x, which is 1
  printf("doubly_nested_by_reference %d\n", doubly_nested_by_reference());
  // 8 uses of x + y, which is 3
  printf("triply_nested %d\n", triply_nested());
  // 4 uses of y, which is 2
  printf("doubly_nested_by_copy %d\n", doubly_nested_by_copy());
  // 2 * (2 * 1 + 1) + 10
  printf("statement_after_the_inner_one %d\n", statement_after_the_inner_one());
  // 4 uses of a, which is 3
  printf("ordinary_variable %d\n", ordinary_variable());
  // 4 uses of a, which is 5
  printf("generic_in_function_template %ld\n", generic_in_function_template<int>(5));
  // base 100, k is 1, and v * w is 10, 20, 20, 40: 4 * 101 + 90
  printf("member %ld\n", Holder<int>{100}.member());
  return 0;
}

// CHECK: doubly_nested_by_reference 4
// CHECK-NEXT: triply_nested 24
// CHECK-NEXT: doubly_nested_by_copy 8
// CHECK-NEXT: statement_after_the_inner_one 16
// CHECK-NEXT: ordinary_variable 12
// CHECK-NEXT: generic_in_function_template 20
// CHECK-NEXT: member 494
