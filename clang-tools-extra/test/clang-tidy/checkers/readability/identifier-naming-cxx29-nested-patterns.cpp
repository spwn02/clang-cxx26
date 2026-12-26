// RUN: %check_clang_tidy -std=c++29 %s readability-identifier-naming %t -- -config="{CheckOptions: {readability-identifier-naming.LocalVariableCase: UPPER_CASE, readability-identifier-naming.ParameterCase: UPPER_CASE}}"
// RUN: clang++ -std=c++29 -fsyntax-only %t.cpp

// A statement whose case condition selects between alternatives (an or-pattern)
// keeps its handler in the instantiations of the condition (see
// identifier-naming-cxx29-patterns.cpp). A statement in that handler has its own
// handler in the instantiations of its own condition: a use there of a
// declaration of the outer pattern, of the inner pattern or of a parameter is
// renamed as well, or the fixed code does not compile.

struct Pair {
  int first;
  int second;
};

int nested_if(Pair SUBJECT, Pair OTHER_SUBJECT, int bonus) {
  // CHECK-MESSAGES: :[[@LINE-1]]:53: warning: invalid case style for parameter 'bonus'
  // CHECK-FIXES: int nested_if(Pair SUBJECT, Pair OTHER_SUBJECT, int BONUS) {
  if (case [0, int value] or [int value, 0] = SUBJECT) {
    // CHECK-MESSAGES: :[[@LINE-1]]:20: warning: invalid case style for local variable 'value'
    // CHECK-MESSAGES: :[[@LINE-2]]:35: warning: invalid case style for local variable 'value'
    // CHECK-FIXES: if (case [0, int VALUE] or [int VALUE, 0] = SUBJECT) {
    if (case [1, int other] or [int other, 1] = OTHER_SUBJECT)
      // CHECK-MESSAGES: :[[@LINE-1]]:22: warning: invalid case style for local variable 'other'
      // CHECK-MESSAGES: :[[@LINE-2]]:37: warning: invalid case style for local variable 'other'
      // CHECK-FIXES: if (case [1, int OTHER] or [int OTHER, 1] = OTHER_SUBJECT)
      return value + other + bonus + SUBJECT.first;
      // CHECK-FIXES: return VALUE + OTHER + BONUS + SUBJECT.first;
  }
  return 0;
}

int nested_if_unbraced(Pair SUBJECT, Pair OTHER_SUBJECT) {
  if (case [0, int first_value] or [int first_value, 0] = SUBJECT)
    // CHECK-MESSAGES: :[[@LINE-1]]:20: warning: invalid case style for local variable 'first_value'
    // CHECK-MESSAGES: :[[@LINE-2]]:41: warning: invalid case style for local variable 'first_value'
    // CHECK-FIXES: if (case [0, int FIRST_VALUE] or [int FIRST_VALUE, 0] = SUBJECT)
    if (case [1, int second_value] or [int second_value, 1] = OTHER_SUBJECT)
      // CHECK-MESSAGES: :[[@LINE-1]]:22: warning: invalid case style for local variable 'second_value'
      // CHECK-MESSAGES: :[[@LINE-2]]:44: warning: invalid case style for local variable 'second_value'
      // CHECK-FIXES: if (case [1, int SECOND_VALUE] or [int SECOND_VALUE, 1] = OTHER_SUBJECT)
      return first_value + second_value;
      // CHECK-FIXES: return FIRST_VALUE + SECOND_VALUE;
  return 0;
}

int nested_while(Pair SUBJECT, Pair OTHER_SUBJECT, int bonus) {
  // CHECK-MESSAGES: :[[@LINE-1]]:56: warning: invalid case style for parameter 'bonus'
  // CHECK-FIXES: int nested_while(Pair SUBJECT, Pair OTHER_SUBJECT, int BONUS) {
  int TOTAL = 0;
  while (case [0, int value] or [int value, 0] = SUBJECT) {
    // CHECK-MESSAGES: :[[@LINE-1]]:23: warning: invalid case style for local variable 'value'
    // CHECK-MESSAGES: :[[@LINE-2]]:38: warning: invalid case style for local variable 'value'
    // CHECK-FIXES: while (case [0, int VALUE] or [int VALUE, 0] = SUBJECT) {
    while (case [1, int other] or [int other, 1] = OTHER_SUBJECT) {
      // CHECK-MESSAGES: :[[@LINE-1]]:25: warning: invalid case style for local variable 'other'
      // CHECK-MESSAGES: :[[@LINE-2]]:40: warning: invalid case style for local variable 'other'
      // CHECK-FIXES: while (case [1, int OTHER] or [int OTHER, 1] = OTHER_SUBJECT) {
      TOTAL += value + other + bonus + SUBJECT.first;
      // CHECK-FIXES: TOTAL += VALUE + OTHER + BONUS + SUBJECT.first;
      break;
    }
    break;
  }
  return TOTAL;
}

int nested_for(Pair SUBJECT, Pair OTHER_SUBJECT) {
  int TOTAL = 0;
  for (int step = 0; case [0, int value] or [int value, 0] = SUBJECT; ++step) {
    // CHECK-MESSAGES: :[[@LINE-1]]:12: warning: invalid case style for local variable 'step'
    // CHECK-MESSAGES: :[[@LINE-2]]:35: warning: invalid case style for local variable 'value'
    // CHECK-MESSAGES: :[[@LINE-3]]:50: warning: invalid case style for local variable 'value'
    // CHECK-FIXES: for (int STEP = 0; case [0, int VALUE] or [int VALUE, 0] = SUBJECT; ++STEP) {
    for (int inner = 0; case [1, int other] or [int other, 1] = OTHER_SUBJECT; ++inner) {
      // CHECK-MESSAGES: :[[@LINE-1]]:14: warning: invalid case style for local variable 'inner'
      // CHECK-MESSAGES: :[[@LINE-2]]:38: warning: invalid case style for local variable 'other'
      // CHECK-MESSAGES: :[[@LINE-3]]:53: warning: invalid case style for local variable 'other'
      // CHECK-FIXES: for (int INNER = 0; case [1, int OTHER] or [int OTHER, 1] = OTHER_SUBJECT; ++INNER) {
      TOTAL += value + other + step + inner;
      // CHECK-FIXES: TOTAL += VALUE + OTHER + STEP + INNER;
      break;
    }
    break;
  }
  return TOTAL;
}

int in_match_arm(Pair SUBJECT, Pair OTHER_SUBJECT, int bonus) {
  // CHECK-MESSAGES: :[[@LINE-1]]:56: warning: invalid case style for parameter 'bonus'
  // CHECK-FIXES: int in_match_arm(Pair SUBJECT, Pair OTHER_SUBJECT, int BONUS) {
  match (SUBJECT) {
    case [0, int value] or [int value, 0] => {
      // CHECK-MESSAGES: :[[@LINE-1]]:18: warning: invalid case style for local variable 'value'
      // CHECK-MESSAGES: :[[@LINE-2]]:33: warning: invalid case style for local variable 'value'
      // CHECK-FIXES: case [0, int VALUE] or [int VALUE, 0] => {
      if (case [1, int other] or [int other, 1] = OTHER_SUBJECT)
        // CHECK-MESSAGES: :[[@LINE-1]]:24: warning: invalid case style for local variable 'other'
        // CHECK-MESSAGES: :[[@LINE-2]]:39: warning: invalid case style for local variable 'other'
        // CHECK-FIXES: if (case [1, int OTHER] or [int OTHER, 1] = OTHER_SUBJECT)
        return value + other + bonus;
        // CHECK-FIXES: return VALUE + OTHER + BONUS;
      return 0;
    }
    case _ => return bonus;
    // CHECK-FIXES: case _ => return BONUS;
  }
}
