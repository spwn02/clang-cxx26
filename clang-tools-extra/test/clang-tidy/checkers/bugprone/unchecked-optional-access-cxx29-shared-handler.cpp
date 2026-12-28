// RUN: %check_clang_tidy -std=c++29 %s bugprone-unchecked-optional-access %t -- -- -I %S/Inputs/unchecked-optional-access

#include "absl/types/optional.h"

// A case condition (C++29, P2688) with an or-pattern has a copy of its handler
// for each of the alternatives. The parts of the handler that do not depend on
// what the pattern binds are the same nodes of the syntax tree in all of the
// copies, and each of the copies evaluates them to values of its own. The
// dataflow framework asserted that the values of an expression agree where the
// states of the copies meet (after the statement), and read the value of an
// operand of '&&', '||' and '?:' in the state of the copy that its analysis
// had come to last.

struct Pair {
  int first;
  int second;
};

bool condition();
void sink(int);

// The condition 'condition() and opt' is in the handler of both copies, and
// its blocks are consumed where the copies meet.
void shared_condition(Pair p, const absl::optional<int> &opt, int *q) {
  if (case [0, int a1] or [int a1, 0] = p) {
    if (condition() and opt) {
      sink(*opt);
      q = &p.first;
    }
  }
}

void shared_access(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a2] or [int a2, 0] = p) {
    sink(opt.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void checked_before(Pair p, const absl::optional<int> &opt) {
  if (!opt)
    return;
  if (case [0, int a3] or [int a3, 0] = p) {
    sink(*opt);
  }
}

void after_the_statement(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a4] or [int a4, 0] = p) {
    if (condition() and opt)
      sink(*opt);
  }
  sink(*opt);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
}

void binding_and_check(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a5] or [int a5, 0] = p) {
    if (opt)
      sink(*opt + a5);
    sink(*opt);
    // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void in_the_condition(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a6] or [int a6, 0] = p and (condition() or opt)) {
    sink(*opt);
    // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void in_the_condition_checked(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a7] or [int a7, 0] = p and opt) {
    sink(*opt);
  }
}

void conditional_operator(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a8] or [int a8, 0] = p) {
    sink(condition() ? 1 : (opt ? *opt : 2));
    sink(condition() ? *opt : 2);
    // CHECK-MESSAGES: :[[@LINE-1]]:25: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

// The value of an operand of '&&' is the one of the copy that the operator
// belongs to: the flow condition of the copy has the value of 'a' that its
// own evaluation of 'condition()' gave, and says that 'a && !opt' is false
// only if the operand is that value.
void operand_of_the_copy(Pair p, const absl::optional<int> &opt) {
  if (case [0, int a9] or [int a9, 0] = p) {
    bool a = condition();
    if (a) {
      if (a && !opt)
        return;
      sink(*opt);
      bool c = a && opt.has_value();
      if (c)
        sink(*opt);
    }
  }
}

void operand_of_the_copy_swapped(Pair p, const absl::optional<int> &opt) {
  if (case [int a10, 0] or [0, int a10] = p) {
    bool a = condition();
    if (a) {
      if (a && !opt)
        return;
      sink(*opt);
      bool c = a && opt.has_value();
      if (c)
        sink(*opt);
    }
  }
}
