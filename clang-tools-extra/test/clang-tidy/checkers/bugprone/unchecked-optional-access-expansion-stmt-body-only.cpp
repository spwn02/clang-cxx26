// RUN: %check_clang_tidy -std=c++29 %s bugprone-unchecked-optional-access %t -- -- -I %S/Inputs/unchecked-optional-access

#include "absl/types/optional.h"

// The check looks for the functions that call a member function of an optional,
// and a traversal of the syntax tree reaches the dependent pattern of the body
// of an expansion statement ('template for'), not the instantiations of the
// body for the elements of the range. Where the optional is the loop variable
// (or the type of the variable depends on the range in some other way), the
// calls are unresolved in the pattern, and the function was not looked at.

struct Two {
  absl::optional<int> x;
  absl::optional<int> y;
};
struct Pair {
  int first;
  int second;
};

void sink(int);
bool condition();

void loop_variable_is_the_optional(Two t) {
  template for (auto &v : t) {
    sink(*v);
    // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void checked_in_the_body(Two t) {
  template for (auto &v : t) {
    if (v)
      sink(*v);
  }
}

void checked_by_early_exit(Two t) {
  template for (auto &v : t) {
    if (!v)
      return;
    sink(*v);
  }
}

void checked_and_then_not(Two t) {
  template for (auto &v : t) {
    if (v)
      sink(*v);
    sink(v.value());
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}

void a_part_of_the_condition(Two t, bool b) {
  template for (auto &v : t) {
    if (b && v) {
      sink(*v);
    } else if (!b) {
      sink(v.value());
      // CHECK-MESSAGES: :[[@LINE-1]]:12: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
    }
  }
}

void nested(Two t, Two u) {
  template for (auto &v : t) {
    template for (auto &w : u) {
      if (v && w)
        sink(*v + *w);
      sink(*w);
      // CHECK-MESSAGES: :[[@LINE-1]]:13: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
    }
  }
}

// An optional that is not the loop variable, with the part of the body that
// does not depend on the element evaluated once for each of them.
void shared_part_of_the_body(Pair p, const absl::optional<int> &opt) {
  template for (auto v : p) {
    bool a = condition();
    if (a) {
      bool c = a && opt.has_value();
      if (c)
        sink(*opt);
      if (a && !opt)
        return;
      sink(*opt);
    }
    sink(*opt + v);
    // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: unchecked access to optional value [bugprone-unchecked-optional-access]
  }
}
