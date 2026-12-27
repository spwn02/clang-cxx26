// RUN: %check_clang_tidy -std=c++29 %s misc-const-correctness %t -- \
// RUN:   -config="{CheckOptions: {misc-const-correctness.TransformValues: true, misc-const-correctness.WarnPointersAsValues: true, misc-const-correctness.TransformPointersAsValues: true}}"

// A pattern of a case condition (C++29, P2688) that binds a reference to
// non-const behind the braces of a pointer subject (`{int &v}`) binds it to what
// the pointer points to: the pointee is mutated, the pointer is not. The
// analysis took the pattern as a mutation of the pointer too, and the pointer
// that is never changed did not get the `const` of a pointer.

void sink(int);

void pointer_whose_pointee_is_written() {
  int x = 0;
  int *p = &x;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: variable 'p' of type 'int *' can be declared 'const'
  // CHECK-FIXES: int *const p = &x;
  if (case {int &v} = p) {
    v = 1;
  }
}

void pointer_whose_pointee_is_not_written() {
  int x = 0;
  int *p = &x;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: variable 'p' of type 'int *' can be declared 'const'
  // CHECK-FIXES: int *const p = &x;
  if (case {int &v} = p) {
    sink(v);
  }
}

void pointer_in_a_match() {
  int x = 0;
  int *p = &x;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: variable 'p' of type 'int *' can be declared 'const'
  // CHECK-FIXES: int *const p = &x;
  match (p) {
    case {int &v} => v = 1;
    case _ => sink(0);
  };
}

// A reference that is bound to the pointer itself (no braces) can write to it.

void reference_to_the_pointer() {
  int x = 0;
  int *p = &x;
  if (case int *&q = p) {
    q = nullptr;
  }
}

// A pointee that is only read by a reference to const does not need the
// pointee to be mutable, and the pointee of the pointer is not written: the
// variable that holds the pointee can be const.

void reference_to_const_pointee() {
  int x = 0;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: variable 'x' of type 'int' can be declared 'const'
  // CHECK-FIXES: int const x = 0;
  const int *p = &x;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: variable 'p' of type 'const int *' can be declared 'const'
  // CHECK-FIXES: const int *const p = &x;
  if (case {const int &v} = p) {
    sink(v);
  }
}
