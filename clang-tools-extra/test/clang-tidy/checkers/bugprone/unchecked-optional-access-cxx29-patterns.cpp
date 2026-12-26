// RUN: %check_clang_tidy -std=c++29 %s bugprone-unchecked-optional-access %t -- -- -I %S/Inputs/unchecked-optional-access

#include "absl/types/optional.h"

// A struct pattern of a case condition (C++29) declares an implicit structured
// binding declaration of the subject: the dataflow framework evaluates the
// member expression of each of its bindings, the field a '_' pattern leaves
// unused included, and asserted on a field that no other code of the function
// refers to.

struct Pair {
  int first;
  int second;
};

void sink(int);

void unused_field(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a1] = p) {
    sink(a1);
  }
  opt.value();
}
// CHECK-MESSAGES: :[[@LINE-2]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void expression_pattern(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a2] = p) {
    sink(a2);
  }
  opt.value();
}
// CHECK-MESSAGES: :[[@LINE-2]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void or_pattern(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a3] or [int a3, 0] = p) {
    sink(a3);
  }
  opt.value();
}
// CHECK-MESSAGES: :[[@LINE-2]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void checked_after_the_pattern(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a4] = p) {
    sink(a4);
  }
  if (opt.has_value())
    opt.value();
}

void checked_in_the_rest_of_the_condition(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a5] = p and opt.has_value()) {
    sink(opt.value());
  }
}

void checked_in_the_rest_of_the_condition_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a6] or [int a6, _] = p and opt.has_value()) {
    sink(opt.value());
  }
}

void unchecked_in_the_handler(Pair p, const absl::optional<int> &opt) {
  while (case [_, int a7] = p) {
    sink(opt.value());
    break;
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void nested_pattern(Pair p, const absl::optional<int> &opt) {
  if (case [_, _] = p) {
    sink(opt.value());
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

int match_selection(Pair p, const absl::optional<int> &opt) {
  int r = match (p) {
    case [_, int a8] => a8;
  };
  return r + opt.value();
}
// CHECK-MESSAGES: :[[@LINE-2]]:14: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

int match_selection_with_a_fallback(Pair p, const absl::optional<int> &opt) {
  int r = match (p) {
    case [0, int a9] => a9;
    case _ => 0;
  };
  return r + opt.value();
}
// CHECK-MESSAGES: :[[@LINE-2]]:14: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

// The rest of the condition of an expanded case condition is evaluated in the
// blocks of the control flow graph that end in the statement, and the analysis
// of the optional has to branch on it there: the checks in it hold in the
// handler, as the operands of the '&&' of the plain form do.

bool other(int);

void checked_in_two_conjuncts_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a10] or [int a10, _] = p and opt.has_value() and other(a10)) {
    sink(opt.value());
  }
}

void checked_in_two_conjuncts_plain(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a11] = p and opt.has_value() and other(a11)) {
    sink(opt.value());
  }
}

void checked_in_a_nested_conjunction_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a12] or [int a12, _] = p and (other(a12) && opt.has_value())) {
    sink(opt.value());
  }
}

void checked_in_a_nested_conjunction_plain(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a13] = p and (other(a13) && opt.has_value())) {
    sink(opt.value());
  }
}

void checked_in_a_while_condition_expanded(Pair p, const absl::optional<int> &opt) {
  while (case [_, int a14] or [int a14, _] = p and opt.has_value()) {
    sink(opt.value());
    break;
  }
}

void checked_in_a_for_condition_expanded(Pair p, const absl::optional<int> &opt) {
  for (; case [_, int a15] or [int a15, _] = p and opt.has_value();) {
    sink(opt.value());
    break;
  }
}

void not_checked_by_a_disjunction_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a16] or [int a16, _] = p and (opt.has_value() || other(a16))) {
    sink(opt.value());
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void not_checked_by_a_disjunction_plain(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a17] = p and (opt.has_value() || other(a17))) {
    sink(opt.value());
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void unchecked_after_a_negation_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a18] or [int a18, _] = p and !opt.has_value()) {
    sink(opt.value());
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void unchecked_after_a_negation_plain(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a19] = p and !opt.has_value()) {
    sink(opt.value());
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void checked_in_the_condition_not_after_it_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a20] or [int a20, _] = p and opt.has_value()) {
  }
  sink(opt.value());
}
// CHECK-MESSAGES: :[[@LINE-2]]:8: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void checked_in_the_condition_not_after_it_plain(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a21] = p and opt.has_value()) {
  }
  sink(opt.value());
}
// CHECK-MESSAGES: :[[@LINE-2]]:8: warning: unchecked access to optional value [bugprone-unchecked-optional-access]

void checked_by_the_conversion_to_bool_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a22] or [int a22, _] = p and opt) {
    sink(opt.value());
  }
}

void checked_by_the_conversion_to_bool_plain(Pair p, const absl::optional<int> &opt) {
  if (case [_, int a23] = p and opt) {
    sink(opt.value());
  }
}

void checked_by_a_chain_of_conversions_expanded(Pair p, const absl::optional<int> &opt, bool flag) {
  if (case [_, int a24] or [int a24, _] = p and flag and opt) {
    sink(opt.value());
  }
}
