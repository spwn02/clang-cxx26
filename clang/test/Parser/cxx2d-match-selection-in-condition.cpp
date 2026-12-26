// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wno-unused-value -verify %s

// A match expression is an expression like any other: it is parsed as the
// condition of if, if constexpr, while, for and switch, as the init-statement
// of those, as the operand of a conditional operator and as an initializer.
// `match` is an identifier, and the first token of a condition that is an
// identifier is taken for a declaration when a type could follow it, so the
// condition has to recognise the match prefix before it probes for a
// declaration. It used to report `use of undeclared identifier 'match'` and
// `expected unqualified-id` when the match was the whole condition, or its
// leftmost operand.

constexpr int if_condition() {
  if (match (0) -> bool { case _ => true; })
    return 1;
  return 2;
}
static_assert(if_condition() == 1);

constexpr int if_condition_else() {
  if (match (0) -> bool { case 1 => true; case _ => false; })
    return 1;
  else
    return 2;
}
static_assert(if_condition_else() == 2);

constexpr int if_constexpr_condition() {
  if constexpr (match (0) -> bool { case _ => true; })
    return 1;
  else
    return 2;
}
static_assert(if_constexpr_condition() == 1);

constexpr int if_constexpr_condition_false() {
  if constexpr (match (0) -> bool { case 1 => true; case _ => false; })
    return 1;
  else
    return 2;
}
static_assert(if_constexpr_condition_false() == 2);

// The match is the leftmost operand of a larger condition.
constexpr int if_operand() {
  if (match (0) -> bool { case _ => true; } && true)
    return 1;
  return 2;
}
static_assert(if_operand() == 1);

constexpr int if_constexpr_operand() {
  if constexpr (match (0) -> bool { case _ => true; } && !false)
    return 1;
  else
    return 2;
}
static_assert(if_constexpr_operand() == 1);

// The condition names a pattern variable of the match: it is the match's own.
constexpr int if_pattern_variable() {
  if (match (3) -> bool { case int n => n == 3; })
    return 1;
  return 2;
}
static_assert(if_pattern_variable() == 1);

// A match as the init-statement of if, if constexpr, switch.
constexpr int if_init_statement() {
  if (match (7) -> int { case int n => n; }; true)
    return 1;
  return 2;
}
static_assert(if_init_statement() == 1);

constexpr int if_constexpr_init_statement() {
  if constexpr (match (7) -> int { case int n => n; }; true)
    return 1;
  else
    return 2;
}
static_assert(if_constexpr_init_statement() == 1);

constexpr int switch_init_statement() {
  switch (match (7) -> int { case int n => n; }; 3) {
  case 3:
    return 1;
  default:
    return 2;
  }
}
static_assert(switch_init_statement() == 1);

constexpr int while_condition() {
  int count = 0;
  while (match (count) -> bool { case 0 => true; case _ => false; })
    ++count;
  return count;
}
static_assert(while_condition() == 1);

constexpr int while_operand() {
  int count = 0;
  while (match (count) -> bool { case 3 => false; case _ => true; } && count < 5)
    ++count;
  return count;
}
static_assert(while_operand() == 3);

constexpr int switch_condition() {
  switch (match (3) -> int { case int n => n; }) {
  case 3:
    return 1;
  default:
    return 2;
  }
}
static_assert(switch_condition() == 1);

constexpr int for_init() {
  int count = 0;
  for (match (0) -> int { case _ => 0; }; count < 2; ++count) {
  }
  return count;
}
static_assert(for_init() == 2);

constexpr int for_condition() {
  int count = 0;
  for (int i = 0; match (i) -> bool { case 3 => false; case _ => true; }; ++i)
    ++count;
  return count;
}
static_assert(for_condition() == 3);

constexpr int for_init_and_condition() {
  int count = 0;
  for (match (1) -> int { case int n => n; }; match (count) -> bool { case 2 => false; case _ => true; }; ++count) {
  }
  return count;
}
static_assert(for_init_and_condition() == 2);

constexpr int conditional_operator(bool b) {
  return b ? match (0) -> int { case _ => 1; } : 2;
}
static_assert(conditional_operator(true) == 1);
static_assert(conditional_operator(false) == 2);

constexpr int conditional_operator_condition() {
  return match (0) -> bool { case _ => true; } ? 1 : 2;
}
static_assert(conditional_operator_condition() == 1);

constexpr int do_while_condition() {
  int count = 0;
  do {
    ++count;
  } while (match (count) -> bool { case 3 => false; case _ => true; });
  return count;
}
static_assert(do_while_condition() == 3);

// The forms that worked before keep working: a parenthesized match, a negated
// one, a match that initializes a condition variable, a match test.
constexpr int parenthesized() {
  if ((match (0) -> bool { case _ => true; }))
    return 1;
  return 2;
}
static_assert(parenthesized() == 1);

constexpr int negated() {
  if (!match (0) -> bool { case _ => true; })
    return 1;
  return 2;
}
static_assert(negated() == 2);

constexpr int condition_variable() {
  if (int n = match (4) -> int { case int m => m; })
    return n;
  return 0;
}
static_assert(condition_variable() == 4);

constexpr int match_test() {
  if constexpr (match (0, case 0))
    return 1;
  else
    return 2;
}
static_assert(match_test() == 1);

// The same in a template, where the match is parsed once and substituted.
template <int N>
constexpr int template_if_condition() {
  if (match (N) -> bool { case 0 => true; case _ => false; })
    return 1;
  return 2;
}
static_assert(template_if_condition<0>() == 1);
static_assert(template_if_condition<5>() == 2);

template <int N>
constexpr int template_if_constexpr_condition() {
  if constexpr (match (N) -> bool { case 0 => true; case _ => false; })
    return 1;
  else
    return 2;
}
static_assert(template_if_constexpr_condition<0>() == 1);
static_assert(template_if_constexpr_condition<5>() == 2);

template <int N>
constexpr int template_while_condition() {
  int count = 0;
  while (match (count) -> bool { case N => false; case _ => true; })
    ++count;
  return count;
}
static_assert(template_while_condition<4>() == 4);

template <int N>
constexpr int template_for_condition() {
  int count = 0;
  for (match (N) -> int { case int n => n; }; match (count) -> bool { case N => false; case _ => true; }; ++count) {
  }
  return count;
}
static_assert(template_for_condition<3>() == 3);

template <class T>
constexpr int template_switch_condition(T value) {
  switch (match (value) -> int { case int n => n; case _ => 0; }) {
  case 3:
    return 1;
  default:
    return 2;
  }
}
static_assert(template_switch_condition(3) == 1);
static_assert(template_switch_condition(4) == 2);

// A type named `match` still begins a declaration in a condition and in an
// init-statement, whose declarator is parenthesized or not.
namespace type_named_match {
struct match {
  int value;
  constexpr operator bool() const { return value != 0; }
};

constexpr int condition_declaration() {
  if (match m = match{2})
    return m.value;
  return 0;
}
static_assert(condition_declaration() == 2);

constexpr int init_statement_declaration() {
  if (match m{3}; m.value == 3)
    return 1;
  return 0;
}
static_assert(init_statement_declaration() == 1);

constexpr int for_init_declaration() {
  int sum = 0;
  for (match m{4}; sum < m.value; ++sum) {
  }
  return sum;
}
static_assert(for_init_declaration() == 4);

constexpr int while_declaration() {
  int count = 0;
  while (match m = match{count < 2})
    ++count;
  return count;
}
static_assert(while_declaration() == 2);
} // namespace type_named_match

// An object or a function named `match` is called, not a match expression.
namespace function_named_match {
constexpr bool match(int value) { return value == 1; }

constexpr int if_call() {
  if (match(1))
    return 1;
  return 2;
}
static_assert(if_call() == 1);

constexpr int while_call() {
  int count = 0;
  while (match(count + 1))
    ++count;
  return count;
}
static_assert(while_call() == 1);

constexpr int for_call() {
  int count = 0;
  for (match(1); count < 2; ++count) {
  }
  return count;
}
static_assert(for_call() == 2);
} // namespace function_named_match

namespace object_named_match {
constexpr auto match = [](int value) { return value == 1; };

constexpr int if_call() {
  if (match(1))
    return 1;
  return 2;
}
static_assert(if_call() == 1);

constexpr int while_call() {
  int count = 0;
  while (match(count + 1))
    ++count;
  return count;
}
static_assert(while_call() == 1);

constexpr int for_condition_call() {
  int count = 0;
  for (int i = 0; match(i); ++i)
    ++count;
  return count;
}
static_assert(for_condition_call() == 0);
} // namespace object_named_match

// A condition that is not a match is still diagnosed as before.
void errors(int value) {
  if (match (value) -> bool { case _ => true; case _ => false; }) // expected-error {{match case is redundant}}
    return;
  while (match (value) -> bool { }) // expected-error {{match expression is not exhaustive; example of a missing case: 0}}
    return;
}
