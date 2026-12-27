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

// A case condition that is not the first term of its condition. The control
// flow graph evaluates the terms before it in the blocks that lead to its
// pattern test, and the block of the pattern test ends in the whole condition:
// the analysis of the optional asked for the value of the case condition as an
// operand of the '&&' of the condition, and no block held it.

bool condition();

void case_after_a_term_plain(Pair p, const absl::optional<int> &opt) {
  if (condition() and case [0, int a25] = p) {
    sink(a25);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void case_after_a_term_expanded(Pair p, const absl::optional<int> &opt) {
  if (condition() and case [0, int a26] or [int a26, 0] = p) {
    sink(a26);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void case_after_the_optional_expanded(Pair p, const absl::optional<int> &opt) {
  if (opt and case [0, int a27] or [int a27, 0] = p) {
    sink(opt.value());
  }
}

void case_after_the_optional_plain(Pair p, const absl::optional<int> &opt) {
  if (opt and case [0, int a28] = p) {
    sink(opt.value());
  }
}

void case_after_a_negation_expanded(Pair p, const absl::optional<int> &opt) {
  if (!condition() and case [0, int a29] or [int a29, 0] = p) {
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void case_after_the_negated_optional_expanded(Pair p, const absl::optional<int> &opt) {
  if (!opt and case [0, int a30] or [int a30, 0] = p) {
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void case_after_two_terms_expanded(Pair p, const absl::optional<int> &opt) {
  if (condition() && condition() and case [0, int a31] or [int a31, 0] = p) {
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void case_after_two_terms_checked_expanded(Pair p, const absl::optional<int> &opt) {
  if (condition() && opt and case [0, int a32] or [int a32, 0] = p) {
    sink(opt.value());
  }
}

void case_after_a_term_in_a_while_expanded(Pair p, const absl::optional<int> &opt) {
  while (condition() and case [0, int a33] or [int a33, 0] = p) {
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
    break;
  }
}

void case_after_a_term_in_a_for_expanded(Pair p, const absl::optional<int> &opt) {
  for (; condition() and case [0, int a34] or [int a34, 0] = p;) {
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
    break;
  }
}

void case_after_a_case_expanded(Pair p, Pair q, const absl::optional<int> &opt) {
  if (case [0, int a35] or [int a35, 0] = p and condition() and case [1, int a36] or [int a36, 1] = q) {
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void case_after_a_case_checked_expanded(Pair p, Pair q, const absl::optional<int> &opt) {
  if (case [0, int a37] or [int a37, 0] = p and opt and case [1, int a38] or [int a38, 1] = q) {
    sink(opt.value());
  }
}

// The handler of an expanded case condition is in its instantiations, one copy
// per alternative, and the dataflow framework has to find the objects the
// statements of every copy construct: a copy it did not visit had no storage
// for its result object.

void assignment_in_the_handler_expanded(Pair p, absl::optional<int> opt) {
  if (case [0, int a39] or [int a39, 0] = p and condition()) {
    opt = 3;
  } else {
    opt = 4;
  }
  opt.value();
}

void assignment_in_the_handler_plain(Pair p, absl::optional<int> opt) {
  if (case [0, int a40] = p and condition()) {
    opt = 3;
  } else {
    opt = 4;
  }
  opt.value();
}

void reset_in_the_handler_expanded(Pair p, absl::optional<int> opt) {
  if (opt.has_value()) {
    if (case [0, int a41] or [int a41, 0] = p and condition()) {
      opt = absl::nullopt;
    }
    opt.value();
    // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void copy_in_the_handler_expanded(Pair p, absl::optional<int> opt) {
  if (case [0, int a42] or [int a42, 0] = p and condition()) {
    absl::optional<int> copy = opt;
    sink(copy.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

struct Wrapper {
  Wrapper(int);
  ~Wrapper();
  int get() const;
};

Wrapper makeWrapper(int);

void objects_in_the_handler_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a43] or [int a43, 0] = p and condition()) {
    Wrapper w = makeWrapper(a43);
    Wrapper v(w.get());
    sink(v.get() + Wrapper(1).get());
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void objects_in_the_handler_of_a_while_expanded(Pair p, const absl::optional<int> &opt) {
  while (case [0, int a44] or [int a44, 0] = p and condition()) {
    Wrapper w = makeWrapper(a44);
    sink(w.get());
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
    break;
  }
}

void objects_in_the_rest_of_the_condition_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a45] or [int a45, 0] = p and makeWrapper(a45).get() > 0) {
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void objects_in_nested_alternatives(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a46] or [int a46, 0] or [1, int a46] or [int a46, 1] or [2, int a46] or [int a46, 2] = p and condition()) {
    Wrapper w = makeWrapper(a46);
    sink(w.get());
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

// A pack pattern binds no object that other code of the function names: the
// dataflow framework created the storage of the implicit declaration the
// pattern projects the subject onto, and asserted on its fields.

void pack_pattern(Pair p, const absl::optional<int> &opt) {
  if (case [auto &&...xs] = p) {
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

template <typename T>
void pack_pattern_in_a_template(T p, const absl::optional<int> &opt) {
  if (case [auto &&...xs] = p) {
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

template void pack_pattern_in_a_template<Pair>(Pair, const absl::optional<int> &);

int pack_pattern_in_a_match(Pair p, const absl::optional<int> &opt) {
  int r = match (p) {
    case [auto &&...xs] => 1;
  };
  return r + opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:14: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void pack_pattern_checked(Pair p, const absl::optional<int> &opt) {
  if (case [auto &&...xs] = p and opt.has_value()) {
    sink(opt.value());
  }
}

// An argument passed by value is a copy of an object that the call constructs.

struct Tag {
  constexpr explicit Tag(int) {}
};

inline constexpr Tag tag{0};

void by_value(Tag);
void by_value(Wrapper);

void argument_by_value_in_the_handler_expanded(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a47] or [int a47, 0] = p) {
    by_value(tag);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void argument_by_value_in_the_handler_with_a_rest_expanded(Pair p, Wrapper w, const absl::optional<int> &opt) {
  if (case [0, int a48] or [int a48, 0] = p and condition()) {
    by_value(w);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

// A case condition that has alternatives is tested once for each of them, and
// every test branches on the condition of the statement and gives it a value
// of its own. The states of two alternatives meet where the statement ends, and
// the values of an expression must agree there: the value of the condition does
// not leave the block that tests the pattern. The condition has an operand
// before the case condition (`condition() and`), which is consumed in a block
// other than the one that evaluates it, and a rest that joins control flow.

void alternatives_joined_with_or_in_the_rest(Pair p, const absl::optional<int> &opt) {
  if (condition() and case [0, int a50] or [int a50, 0] = p and (condition() or condition())) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void alternatives_joined_with_a_case_condition_in_the_rest(Pair p, int r, const absl::optional<int> &opt) {
  if (condition() and case [0, int a51] or [int a51, 0] = p and case 7 = r) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void alternatives_joined_after_a_checked_operand(Pair p, const absl::optional<int> &opt) {
  if (opt.has_value() and case [0, int a52] or [int a52, 0] = p and (condition() or condition())) {
    sink(*opt);
  }
  sink(*opt);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void alternatives_joined_three_alternatives(Pair p, const absl::optional<int> &opt) {
  if (!condition() and case [0, int a53] or [int a53, 0] or [3, int a53] = p and (condition() or condition())) {
    sink(1);
  } else {
    sink(2);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void alternatives_joined_in_a_while(Pair p, const absl::optional<int> &opt) {
  while (condition() and case [0, int a54] or [int a54, 0] = p and (condition() or condition())) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void alternatives_joined_in_a_for(Pair p, const absl::optional<int> &opt) {
  for (int i = 0; condition() and case [0, int a55] or [int a55, 0] = p and (condition() or condition()); ++i) {
    sink(i);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

// The rest still tells what it checks: only the conjunction proves the value.

void rest_checks_the_value_in_a_conjunction(Pair p, const absl::optional<int> &opt) {
  if (condition() and case [0, int a56] or [int a56, 0] = p and (opt.has_value() and condition())) {
    sink(*opt);
  }
}

void rest_checks_the_value_in_a_disjunction(Pair p, const absl::optional<int> &opt) {
  if (condition() and case [0, int a57] or [int a57, 0] = p and (opt.has_value() or condition())) {
    sink(*opt);
    // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void else_of_alternatives_joined(Pair p, const absl::optional<int> &opt) {
  if (condition() and case [0, int a58] or [int a58, 0] = p and case 7 = a58) {
    sink(*opt);
    // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  } else {
    sink(*opt);
    // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

// Several operands before the case condition. The chain `a and b and case ...`
// is `a and (b and case ...)`: the block that tests a pattern evaluates the
// condition of the statement, and with it every `and` on the way to the case
// condition, each of them to a value of its own. Those values left the block
// too, and the states of two alternatives disagreed about them where the
// statement ends.

bool condition2();

void two_operands_before_the_alternatives(Pair p, const absl::optional<int> &opt) {
  if (condition() and condition2() and case [0, int a60] or [int a60, 0] = p and (condition() or condition2())) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void three_operands_before_the_alternatives(Pair p, const absl::optional<int> &opt) {
  if (condition() and condition2() and condition() and case [0, int a61] or [int a61, 0] = p and (condition() or condition2())) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void two_operands_and_a_case_condition_in_the_rest(Pair p, int r, const absl::optional<int> &opt) {
  if (condition() and condition2() and case [0, int a62] or [int a62, 0] = p and case 7 = r) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void two_operands_and_alternatives_in_the_rest(Pair p, Pair q, const absl::optional<int> &opt) {
  if (condition() and condition2() and case [0, int a63] or [int a63, 0] = p and case [0, int b63] or [int b63, 0] = q) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void two_operands_and_a_conditional_in_the_rest(Pair p, const absl::optional<int> &opt) {
  if (condition() and condition2() and case [0, int a64] or [int a64, 0] = p and (condition() ? condition2() : condition())) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void a_plain_case_condition_then_alternatives(Pair p, Pair q, const absl::optional<int> &opt) {
  if (case [0, int a65] = p and case [0, int b65] or [int b65, 0] = q) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void two_operands_in_a_while(Pair p, const absl::optional<int> &opt) {
  while (condition() and condition2() and case [0, int a66] or [int a66, 0] = p and (condition() or condition2())) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void two_operands_in_a_for(Pair p, const absl::optional<int> &opt) {
  for (int i = 0; condition() and condition2() and case [0, int a67] or [int a67, 0] = p and (condition() or condition2()); ++i) {
    sink(i);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void operands_that_check_the_value(Pair p, const absl::optional<int> &opt) {
  if (opt.has_value() and condition() and case [0, int a68] or [int a68, 0] = p and (condition() or condition2())) {
    sink(*opt);
  }
  sink(*opt);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void operand_after_a_check_of_the_value(Pair p, const absl::optional<int> &opt) {
  if (condition() and opt.has_value() and case [0, int a69] or [int a69, 0] = p and (condition() or condition2())) {
    sink(*opt);
  }
}

void negated_check_before_the_alternatives(Pair p, const absl::optional<int> &opt) {
  if (!opt.has_value() and condition() and case [0, int a70] or [int a70, 0] = p and (condition() or condition2())) {
    return;
  }
  sink(*opt);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void a_group_of_operands_before_the_alternatives(Pair p, const absl::optional<int> &opt) {
  if ((condition() or condition2()) and condition() and case [0, int a71] or [int a71, 0] = p and (condition() or condition2())) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void a_group_after_an_operand_before_the_alternatives(Pair p, const absl::optional<int> &opt) {
  if (condition() and (condition() or condition2()) and case [0, int a72] or [int a72, 0] = p and (condition() or condition2())) {
    sink(1);
  }
  opt.value();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}
