// RUN: %clang_analyze_cc1 -std=c++2d -analyzer-checker=core,debug.ExprInspection -verify %s

// The value of a logical operator that is evaluated as a value (the group in
// `(a or (b and c)) and case P = e`, as in `bool v = a or (b and c);`) depends
// on how the block that has it was entered, and the analyzer finds it out from
// the path. Where the leaf of the operand that is the right operand of the
// group is a literal (`true`), what tells the paths apart is dead at the start
// of that block: the paths are one node by the time the operator is visited,
// and the value of the one that was visited first was the value of both, so
// that the path where the operand is `true` was lost.

void clang_analyzer_warnIfReached();
void clang_analyzer_eval(bool);

struct P { int a, b; };

bool cnd();

void group_before_the_case(int m) {
  if ((false or (cnd() and true)) and case _ = m)
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
}

void group_after_the_case(int m) {
  if (case _ = m and (false or (cnd() and true)))
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
}

void group_alone(int m) {
  if ((false or (cnd() and true)) and cnd())
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
}

// The groups that are not conditions of a case: the value is bound to the
// operator, and both of its values are there (the paths are not merged, so
// that the value is both of the two that it has, one on each path).
void group_as_a_value() {
  bool v = false or (cnd() and true);
  if (v)
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
  if (!v)
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
  clang_analyzer_eval(v); // expected-warning {{TRUE}} expected-warning {{FALSE}}
}

void group_as_a_value_in_a_case(int m) {
  bool v = false or (cnd() and true);
  if (case _ = m and v)
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
  clang_analyzer_eval(v); // expected-warning {{TRUE}} expected-warning {{FALSE}}
}

// The operand that is a literal on the other side of the group, and a group
// that is the operand of another group.
void literal_on_the_left(int m) {
  bool v = true and (cnd() or false);
  clang_analyzer_eval(v); // expected-warning {{TRUE}} expected-warning {{FALSE}}
  if (case _ = m and v)
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
}

void nested_groups(int m) {
  bool v = (cnd() and true) or (false and (cnd() or true));
  clang_analyzer_eval(v); // expected-warning {{TRUE}} expected-warning {{FALSE}}
  if (case _ = m and v)
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
}

// A path that was not lost is not found where it does not exist: the groups
// that cannot be true, and the value that a constraint tells.
void group_that_is_false(int m) {
  bool v = false or (cnd() and false);
  clang_analyzer_eval(v); // expected-warning {{FALSE}}
  if (v)
    clang_analyzer_warnIfReached(); // no-warning
  if (case _ = m and v)
    clang_analyzer_warnIfReached(); // no-warning
}

void group_that_is_true() {
  bool v = true or (cnd() and false);
  clang_analyzer_eval(v); // expected-warning {{TRUE}}
  if (!v)
    clang_analyzer_warnIfReached(); // no-warning
}

void group_with_a_constraint(bool c) {
  if (!c)
    return;
  bool v = false or (c and true);
  clang_analyzer_eval(v); // expected-warning {{TRUE}}
  if (!v)
    clang_analyzer_warnIfReached(); // no-warning
}

void both_paths_are_one_value(int m) {
  bool v = (cnd() and true) or (true and !cnd());
  if (v && !v)
    clang_analyzer_warnIfReached(); // no-warning
}

// The groups of a case condition that has a prefix with a pointer: the path
// that dereferences the null pointer is not lost.
int null_through_the_groups(int k, int *ip) {
  if ((ip != nullptr or k == 1) and (k == 2 or (cnd() and ip == nullptr)) and
      case 1 = k)
    return *ip; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int null_through_the_groups_without_a_case(int k, int *ip) {
  if ((ip != nullptr or k == 1) and (k == 2 or (cnd() and ip == nullptr)) and
      k == 1)
    return *ip; // expected-warning {{Dereference of null pointer}}
  return 0;
}
