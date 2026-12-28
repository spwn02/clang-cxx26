// RUN: %check_clang_tidy -std=c++29 %s abseil-unchecked-statusor-access %t -- -header-filter='' -- -I %S/Inputs

#include "absl/status/statusor.h"

// The check looks for the functions that call a member function of a StatusOr,
// and a traversal of the syntax tree reaches the dependent pattern of the body
// of an expansion statement ('template for'), not the instantiations of the
// body for the elements of the range. Where the StatusOr is the loop variable
// (or the type of the variable depends on the range in some other way), the
// calls are unresolved in the pattern, and the function was not looked at.

struct Two {
  absl::StatusOr<int> x;
  absl::StatusOr<int> y;
};

void sink(int);

void loop_variable_is_the_status_or(Two t) {
  template for (auto &v : t) {
    sink(*v);
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to 'absl::StatusOr' value [abseil-unchecked-statusor-access]
  }
}

void checked_in_the_body(Two t) {
  template for (auto &v : t) {
    if (v.ok())
      sink(*v);
  }
}

void checked_by_early_exit(Two t) {
  template for (auto &v : t) {
    if (!v.ok())
      continue;
    sink(*v);
  }
}

void checked_and_then_not(Two t) {
  template for (auto &v : t) {
    if (v.ok())
      sink(*v);
    sink(v.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:12: warning: unchecked access to 'absl::StatusOr' value [abseil-unchecked-statusor-access]
  }
}
