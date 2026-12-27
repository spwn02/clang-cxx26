// RUN: %check_clang_tidy -std=c++29 %s bugprone-unchecked-optional-access %t -- -- -I %S/Inputs/unchecked-optional-access

#include "absl/types/optional.h"

// The control flow graph of a function has the code of the instantiations of an
// expansion statement ('template for'), one for each element of the range, and
// not the dependent pattern of its body that the traversal of the syntax tree
// reaches. The dataflow framework used to look for the result object of the
// records that the instantiations build in the pattern, and to give no storage
// to the variables that the statement declares, and aborted.

struct S {
  S(int);
  int x;
};
struct Pair {
  int a;
  int b;
};
struct Rng {
  static constexpr int n[2] = {1, 2};
  constexpr const int *begin() const { return n; }
  constexpr const int *end() const { return n + 2; }
};
struct Ann {
  constexpr int apply() const { return 1; }
};
template <class T> struct Holder {
  static constexpr Ann items[] = {Ann{}, Ann{}};
};
void use(int);
Pair make();

// A function template instantiation keeps the pattern of the body next to the
// instantiations.
template <class T>
S in_template(const absl::optional<int> &opt) {
  S s{0};
  template for (constexpr Ann x : Holder<T>::items) {
    constexpr Ann a = x;
    s = S{a.apply()};
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  return s;
}
template S in_template<int>(const absl::optional<int> &);

// The same in a function that is not a template.
S plain(const absl::optional<int> &opt) {
  S s{0};
  template for (constexpr Ann x : Holder<int>::items) {
    constexpr Ann a = x;
    s = S{a.apply()};
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  return s;
}

// The code of the body is analyzed once for each element: a check in the body
// covers the access in the body, and an access that nothing checks is found.
int checked_in_body(Pair p, const absl::optional<int> &opt) {
  int sum = 0;
  template for (auto v : p) {
    if (opt.has_value())
      sum += opt.value();
    sum += v;
  }
  return sum;
}

int unchecked_in_body(Pair p, const absl::optional<int> &opt) {
  int sum = 0;
  template for (auto v : p) {
    sum += opt.value() + v;
    // CHECK-MESSAGES: :[[@LINE-1]]:12: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
  return sum;
}

// A 'break' leaves the statement: what follows it runs after any number of
// elements, none included.
int break_leaves(const absl::optional<int> &opt) {
  template for (auto v : {1, 2}) {
    if (!opt)
      break;
    use(opt.value() + v);
  }
  return opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

// What the init-statement declares is the state that the body starts from.
int init_statement(const absl::optional<int> &opt) {
  template for (bool ok = opt.has_value(); auto v : {1, 2}) {
    if (ok)
      use(opt.value() + v);
  }
  return 0;
}

// The range is evaluated once, before the first element.
int range_expression(const absl::optional<Pair> &opt) {
  int sum = 0;
  template for (auto v : opt.value()) {
    // CHECK-MESSAGES: :[[@LINE-1]]:26: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
    sum += v;
  }
  return sum;
}

int range_expression_checked(const absl::optional<Pair> &opt) {
  int sum = 0;
  if (opt) {
    template for (auto v : opt.value()) {
      sum += v;
    }
  }
  return sum;
}

// Every kind of range, with records that the instantiations build.
S kinds_of_range(Pair p) {
  S s{0};
  template for (auto v : p) { s = S{v}; S t = S{v}; s = t; }
  template for (auto v : make()) { s = S{v}; }
  template for (constexpr auto v : Rng{}) { s = S{v}; }
  template for (S init = S{3}; auto v : {1, 2}) { s = S{v + init.x}; }
  template for (auto a : {1, 2}) {
    template for (auto b : p) { s = S{a + b}; }
  }
  return s;
}

// A range with no element has no code to analyze.
int empty_range(const absl::optional<int> &opt) {
  int sum = 0;
  template for (auto v : {}) { sum += opt.value(); }
  return sum;
}
