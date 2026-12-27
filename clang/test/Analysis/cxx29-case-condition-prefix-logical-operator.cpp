// RUN: %clang_analyze_cc1 -std=c++2d -analyzer-checker=core -verify %s

// P2688R6 [stmt.pre]: an operand before a case condition in the condition of a
// statement can be a logical operator (`x and (a or b) and case P = e`). The
// control flow of the statement evaluates every operand of the chain as a
// value, to its last term: the block that evaluates the group ends in the `and`
// that joins it to the case condition, its last element is the `||` and not
// the rightmost leaf of the group, and the condition of the branch (the left
// operand of that `and`: `x and (a or b)`) does not contain the case condition.
// The analyzer asserted that the element is the leaf ("could not resolve
// condition"); the case where the group is the rest after the case condition
// is in cxx29-case-condition-rest-logical-operator.cpp.

struct P { int a, b; };

bool cnd();
bool cnd2();

int group_after_an_operand(int k) {
  int *np = nullptr;
  if (cnd() and (cnd() or cnd2()) and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int group_before_an_operand(int k) {
  int *np = nullptr;
  if ((cnd() or cnd2()) and cnd() and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int group_alone(int k) {
  int *np = nullptr;
  if ((cnd() or cnd2()) and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int two_groups(int k) {
  int *np = nullptr;
  if ((cnd() or cnd2()) and (cnd2() or cnd()) and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int conjunction_group(int k) {
  int *np = nullptr;
  if (cnd() and (cnd() and cnd2()) and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int group_and_a_rest(int k) {
  int *np = nullptr;
  if (cnd() and (cnd() or cnd2()) and case 0 = k and (cnd() or cnd2()))
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int group_with_a_struct_pattern(P p) {
  int *np = nullptr;
  if (cnd() and (cnd() or cnd2()) and case [0, int a] = p)
    return *np + a; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int group_with_alternatives(P p) {
  int *np = nullptr;
  if (cnd() and (cnd() or cnd2()) and case [0, int a] or [int a, 0] = p)
    return *np + a; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int group_in_a_while(int k) {
  int *np = nullptr;
  while (cnd() and (cnd() or cnd2()) and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int group_in_a_for(int k) {
  int *np = nullptr;
  for (; cnd() and (cnd() or cnd2()) and case 0 = k;)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int the_group_decides_the_path(int k, int *p) {
  int *np = nullptr;
  if (cnd() and (p == nullptr or p == np) and case 0 = k)
    return *p; // expected-warning {{Dereference of null pointer}}
  return 0;
}

// An operand after the group (`x and (a or b) and y and case P = e`): the
// operands of the chain before the case condition are joined from the left
// (`((x and g) and y) and case`), so the block of the group ends in the `and`
// that joins it to `y`, and the condition of that branch (`x and g`) does not
// hold the case condition either.

int group_then_an_operand(int k) {
  int *np = nullptr;
  if (cnd() and (cnd() or cnd2()) and cnd() and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int group_between_operands(int k) {
  int *np = nullptr;
  if (cnd() and cnd2() and (cnd() or cnd2()) and cnd() and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int two_groups_and_an_operand(int k) {
  int *np = nullptr;
  if ((cnd() or cnd2()) and cnd() and (cnd2() or cnd()) and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int group_then_an_operand_and_alternatives(P p) {
  int *np = nullptr;
  if (cnd() and (cnd() or cnd2()) and cnd() and case [0, int a] or [int a, 0] = p)
    return *np + a; // expected-warning {{Dereference of null pointer}}
  return 0;
}

// The operands that follow the group decide which paths reach the handler.

int the_operands_cannot_all_hold(int k) {
  int *np = nullptr;
  if (cnd() and (k == 1 or k == 2) and k == 3 and case 0 = k)
    return *np;
  return 0;
}

int the_group_and_the_operand_after_it(int k) {
  int *np = nullptr;
  if (cnd() and (k == 1 or k == 2) and k > 0 and case 0 = k)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int the_pointer_is_checked_before_the_group(int k, int *p) {
  if (p != nullptr and (cnd() or cnd2()) and cnd() and case 0 = k)
    return *p;
  return 0;
}

int the_group_can_leave_the_pointer_null(int k, int *p) {
  if (cnd() and (p == nullptr or k == 2) and cnd() and case 0 = k)
    return *p; // expected-warning {{Dereference of null pointer}}
  return 0;
}
