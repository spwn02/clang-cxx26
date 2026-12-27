// RUN: %check_clang_tidy -std=c++29 %s abseil-unchecked-statusor-access %t -- -header-filter='' -- -I %S/Inputs

#include "absl/status/statusor.h"

// A case condition (C++29, P2688) that has alternatives is tested once for each
// of them, and every test gives the condition of the statement a value of its
// own. The values of an expression must agree where the states of two
// alternatives meet (the end of the statement), and the dataflow framework
// asserted on the condition that has an operand before the case condition and
// a rest that joins control flow.

struct Pair {
  int first;
  int second;
};

void sink(int);
bool condition();

void alternatives_joined_with_or_in_the_rest(Pair p, const absl::StatusOr<int> &sor) {
  if (condition() and case [0, int a1] or [int a1, 0] = p and (condition() or condition())) {
    sink(1);
  }
  sor.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: unchecked access to 'absl::StatusOr' value [abseil-unchecked-statusor-access]
}

void alternatives_joined_with_a_case_condition_in_the_rest(Pair p, int r, const absl::StatusOr<int> &sor) {
  if (condition() and case [0, int a2] or [int a2, 0] = p and case 7 = r) {
    sink(1);
  }
  sor.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: unchecked access to 'absl::StatusOr' value [abseil-unchecked-statusor-access]
}

void alternatives_joined_after_a_checked_operand(Pair p, const absl::StatusOr<int> &sor) {
  if (sor.ok() and case [0, int a3] or [int a3, 0] = p and (condition() or condition())) {
    sink(sor.value());
  }
  sor.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: unchecked access to 'absl::StatusOr' value [abseil-unchecked-statusor-access]
}
