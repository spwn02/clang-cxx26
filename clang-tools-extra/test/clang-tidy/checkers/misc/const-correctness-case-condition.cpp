// RUN: %check_clang_tidy -std=c++29 %s misc-const-correctness %t -- \
// RUN:   -config="{CheckOptions: {misc-const-correctness.TransformValues: true, misc-const-correctness.WarnPointersAsValues: false, misc-const-correctness.TransformPointersAsValues: false}}"

// A pattern of a case condition or of a match expression (C++29, P2688) can
// bind a variable to a part of the subject by a reference to non-const. The
// variable is not declared in a declaration statement, and it writes to the
// subject (or to what it points to), so the subject must not become const.

struct P {
  int a;
  int b;
};

void sink(int);

void reference_to_a_member() {
  P s{1, 2};
  if (case [int &a, 0] = s) {
    a = 3;
  }
}

void reference_to_a_member_in_an_or_pattern() {
  P s{1, 2};
  if (case [int &a, 0] or [0, int &a] = s) {
    a = 3;
  }
}

void auto_reference_to_a_member() {
  P s{1, 2};
  if (case [auto &a, 0] = s) {
    a = 3;
  }
}

void reference_that_is_not_written() {
  P s{1, 2};
  if (case [int &a, 0] = s) {
    sink(a);
  }
}

void reference_to_the_pointee() {
  int x = 0;
  int *p = &x;
  if (case {int &v} = p) {
    v = 1;
  }
}

void reference_to_a_member_in_a_match() {
  P s{1, 2};
  match (s) {
    case [int &a, 0] => a = 3;
    case _ => sink(0);
  };
}

void reference_to_a_member_in_a_while() {
  P s{1, 2};
  while (case [int &a, 0] = s) {
    a = 3;
  }
}

// A structured binding declaration that binds by reference is the control: the
// subject is not made const either.

void structured_binding_control() {
  P s{1, 2};
  auto &[x, y] = s;
  x = 3;
}

// What the pattern binds by value, or by a reference to const, does not write to
// the subject.

void value_binding() {
  P s{1, 2};
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: variable 's' of type 'P' can be declared 'const'
  // CHECK-FIXES: P const s{1, 2};
  if (case [int a, 0] = s) {
    sink(a);
  }
}

void reference_to_const_binding() {
  P s{1, 2};
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: variable 's' of type 'P' can be declared 'const'
  // CHECK-FIXES: P const s{1, 2};
  if (case [const int &a, 0] = s) {
    sink(a);
  }
}
