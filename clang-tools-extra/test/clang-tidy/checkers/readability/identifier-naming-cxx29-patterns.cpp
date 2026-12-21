// RUN: %check_clang_tidy -std=c++29 %s readability-identifier-naming %t -- -config="{CheckOptions: {readability-identifier-naming.LocalVariableCase: UPPER_CASE}}"
// RUN: clang++ -std=c++29 -fsyntax-only %t.cpp

// A variable that a pattern declares is renamed where it is declared and at
// every use. The statements below keep the handler (and the rest of the
// condition) in the instantiations of the condition when the pattern selects
// between alternatives; the check has to find the uses there.

using u32 = unsigned;

namespace std {
template <class T> struct alternative_traits;
struct alternative_info {
  decltype(^^int) info;
  bool empty = false;
  consteval alternative_info(decltype(^^int) value, bool empty = false)
      : info(value), empty(empty) {}
};
} // namespace std

inline constexpr int none_marker = 0;

struct Result {
  unsigned state;
  u32 payload;
};

template <> struct std::alternative_traits<Result> {
  static constexpr std::alternative_info alternatives[] = {
      ^^u32, {^^none_marker, true}};
  static constexpr bool has_residual_states = false;
  static constexpr __SIZE_TYPE__ index(const Result &subject) noexcept {
    return subject.state;
  }
  template <__SIZE_TYPE__ I, class Self>
  static constexpr decltype(auto) get(Self &&subject) {
    return (static_cast<Self &&>(subject).payload);
  }
};

struct Single {
  int first;
};

struct Pair {
  int first;
  int second;
};

struct Nested {
  Pair pair;
  int tail;
};

int if_declaration(Single subject) {
  if (case [int value] = subject)
  // CHECK-MESSAGES: :[[@LINE-1]]:17: warning: invalid case style for local variable 'value'
  // CHECK-FIXES: if (case [int VALUE] = subject)
    return value;
  // CHECK-FIXES: return VALUE;
  return 0;
}

int if_or_pattern(Pair subject) {
  if (case [0, int value] or [int value, 0] = subject)
  // CHECK-MESSAGES: :[[@LINE-1]]:20: warning: invalid case style for local variable 'value'
  // CHECK-MESSAGES: :[[@LINE-2]]:35: warning: invalid case style for local variable 'value'
  // CHECK-FIXES: if (case [0, int VALUE] or [int VALUE, 0] = subject)
    return value;
  // CHECK-FIXES: return VALUE;
  return 0;
}

int if_alternative(Result subject) {
  if (case {u32 payload} = subject)
  // CHECK-MESSAGES: :[[@LINE-1]]:17: warning: invalid case style for local variable 'payload'
  // CHECK-FIXES: if (case {u32 PAYLOAD} = subject)
    return static_cast<int>(payload);
  // CHECK-FIXES: return static_cast<int>(PAYLOAD);
  return 0;
}

int if_pack(Pair subject) {
  if (case [int value, auto ...rest] = subject)
  // CHECK-MESSAGES: :[[@LINE-1]]:17: warning: invalid case style for local variable 'value'
  // CHECK-MESSAGES: :[[@LINE-2]]:32: warning: invalid case style for local variable 'rest'
  // CHECK-FIXES: if (case [int VALUE, auto ...REST] = subject)
    return value + (... + rest);
  // CHECK-FIXES: return VALUE + (... + REST);
  return 0;
}

int if_rest_of_the_condition(Pair subject, Single other) {
  if (case [int value, auto ...rest] = subject and case [int more] = other and value > more)
  // CHECK-MESSAGES: :[[@LINE-1]]:17: warning: invalid case style for local variable 'value'
  // CHECK-MESSAGES: :[[@LINE-2]]:32: warning: invalid case style for local variable 'rest'
  // CHECK-MESSAGES: :[[@LINE-3]]:62: warning: invalid case style for local variable 'more'
  // CHECK-FIXES: if (case [int VALUE, auto ...REST] = subject and case [int MORE] = other and VALUE > MORE)
    return value + more;
  // CHECK-FIXES: return VALUE + MORE;
  return 0;
}

int while_loop(Pair subject) {
  int total = 0;
  // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: invalid case style for local variable 'total'
  // CHECK-FIXES: int TOTAL = 0;
  while (case [0, int value] or [int value, 0] = subject) {
    // CHECK-MESSAGES: :[[@LINE-1]]:23: warning: invalid case style for local variable 'value'
    // CHECK-MESSAGES: :[[@LINE-2]]:38: warning: invalid case style for local variable 'value'
    // CHECK-FIXES: while (case [0, int VALUE] or [int VALUE, 0] = subject) {
    total += value;
    // CHECK-FIXES: TOTAL += VALUE;
    subject = {1, 1};
  }
  return total;
  // CHECK-FIXES: return TOTAL;
}

int for_loop(Pair subject) {
  int total = 0;
  // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: invalid case style for local variable 'total'
  // CHECK-FIXES: int TOTAL = 0;
  for (int step = 0; case [0, int value] or [int value, 0] = subject; step += value) {
    // CHECK-MESSAGES: :[[@LINE-1]]:12: warning: invalid case style for local variable 'step'
    // CHECK-MESSAGES: :[[@LINE-2]]:35: warning: invalid case style for local variable 'value'
    // CHECK-MESSAGES: :[[@LINE-3]]:50: warning: invalid case style for local variable 'value'
    // CHECK-FIXES: for (int STEP = 0; case [0, int VALUE] or [int VALUE, 0] = subject; STEP += VALUE) {
    total += step;
    // CHECK-FIXES: TOTAL += STEP;
    subject = {1, 1};
  }
  return total;
  // CHECK-FIXES: return TOTAL;
}

int match_or_pattern(Pair subject) {
  return match (subject) {
    case [0, int value] or [int value, 0] => value;
    // CHECK-MESSAGES: :[[@LINE-1]]:18: warning: invalid case style for local variable 'value'
    // CHECK-MESSAGES: :[[@LINE-2]]:33: warning: invalid case style for local variable 'value'
    // CHECK-FIXES: case [0, int VALUE] or [int VALUE, 0] => VALUE;
    case _ => 0;
  };
}

int match_nested_or_pattern(Nested subject) {
  return match (subject) {
    case [[0 or 1, int left], int right] or [[int left, 0 or 1], int right] => left + right;
    // CHECK-MESSAGES: :[[@LINE-1]]:24: warning: invalid case style for local variable 'left'
    // CHECK-MESSAGES: :[[@LINE-2]]:35: warning: invalid case style for local variable 'right'
    // CHECK-MESSAGES: :[[@LINE-3]]:51: warning: invalid case style for local variable 'left'
    // CHECK-MESSAGES: :[[@LINE-4]]:70: warning: invalid case style for local variable 'right'
    // CHECK-FIXES: case {{\[\[}}0 or 1, int LEFT], int RIGHT] or {{\[\[}}int LEFT, 0 or 1], int RIGHT] => LEFT + RIGHT;
    case _ => 0;
  };
}

int match_alternative(Result subject) {
  return match (subject) {
    case {u32 payload} => static_cast<int>(payload);
    // CHECK-MESSAGES: :[[@LINE-1]]:15: warning: invalid case style for local variable 'payload'
    // CHECK-FIXES: case {u32 PAYLOAD} => static_cast<int>(PAYLOAD);
    case {} => 0;
  };
}

template <class T> int template_if(T subject) {
  if (case [0, int value] or [int value, 0] = subject)
  // CHECK-MESSAGES: :[[@LINE-1]]:20: warning: invalid case style for local variable 'value'
  // CHECK-MESSAGES: :[[@LINE-2]]:35: warning: invalid case style for local variable 'value'
  // CHECK-FIXES: if (case [0, int VALUE] or [int VALUE, 0] = subject)
    return value;
  // CHECK-FIXES: return VALUE;
  return 0;
}
template int template_if<Pair>(Pair);

template <class T> int template_match(T subject) {
  return match (subject) {
    case [0, int value] or [int value, 0] => value;
    // CHECK-MESSAGES: :[[@LINE-1]]:18: warning: invalid case style for local variable 'value'
    // CHECK-MESSAGES: :[[@LINE-2]]:33: warning: invalid case style for local variable 'value'
    // CHECK-FIXES: case [0, int VALUE] or [int VALUE, 0] => VALUE;
    case _ => 0;
  };
}
template int template_match<Pair>(Pair);
