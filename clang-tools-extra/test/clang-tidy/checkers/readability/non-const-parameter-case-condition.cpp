// RUN: %check_clang_tidy -std=c++29 %s readability-non-const-parameter %t -- --

// A pattern of a case condition or of a match expression (C++29, P2688) can
// bind a variable to a part of the subject by a reference to non-const. The
// variable is not declared in a declaration statement, and it writes to the
// data the pointer parameter points to, so the pointer must not become a
// pointer to const.

struct P {
  int a;
  int b;
};

void sink(int);

void reference_to_the_pointee(int *q) {
  if (case {int &a} = q) {
    a = 3;
  }
}

void auto_reference_to_the_pointee(int *q) {
  if (case {auto &a} = q) {
    a = 3;
  }
}

void reference_to_the_pointee_in_an_or_pattern(int *q) {
  if (case {int &a} or {int &a} = q) {
    a = 3;
  }
}

void reference_to_the_pointee_in_a_match(int *q) {
  match (q) {
    case {int &a} => a = 3;
    case _ => sink(0);
  };
}

void reference_to_a_member(P *q) {
  if (case {[int &a, 0]} = q) {
    a = 3;
  }
}

void reference_that_is_not_written(int *q) {
  if (case {int &a} = q) {
    sink(a);
  }
}

// What the pattern binds by value does not write to the data.

void value_of_the_pointee(int *q) {
  // CHECK-MESSAGES: :[[@LINE-1]]:32: warning: pointer parameter 'q' can be pointer to const [readability-non-const-parameter]
  // CHECK-FIXES: {{^}}void value_of_the_pointee(const int *q) {{{$}}
  if (case {int a} = q) {
    sink(a);
  }
}

void reference_to_const_of_the_pointee(int *q) {
  // CHECK-MESSAGES: :[[@LINE-1]]:45: warning: pointer parameter 'q' can be pointer to const [readability-non-const-parameter]
  // CHECK-FIXES: {{^}}void reference_to_const_of_the_pointee(const int *q) {{{$}}
  if (case {const int &a} = q) {
    sink(a);
  }
}

void not_a_subject(int *q) {
  // CHECK-MESSAGES: :[[@LINE-1]]:25: warning: pointer parameter 'q' can be pointer to const [readability-non-const-parameter]
  // CHECK-FIXES: {{^}}void not_a_subject(const int *q) {{{$}}
  int *r = nullptr;
  if (case {int &a} = r) {
    a = 3;
  }
  sink(*q);
}
