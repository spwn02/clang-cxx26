// RUN: %clang_cc1 -std=c++2d -ast-print %s | FileCheck %s

// A statement whose case condition selects between alternatives (an or-pattern,
// a pack pattern) keeps an empty compound statement where the handler was
// written: the handler, the rest of the condition and the increment of a for
// statement are in the instantiations of the condition. -ast-print prints them
// where they were written.

struct Single { int first; };
struct Pair { int first; int second; };

int if_handler(Pair subject) {
  if (case [0, int value] or [int value, 0] = subject)
    return value;
  else
    return -1;
}
// CHECK-LABEL: int if_handler(Pair subject) {
// CHECK:      if (case [0, int value] || [int value, 0] = subject)
// CHECK-NEXT:   return value;
// CHECK-NEXT: else
// CHECK-NEXT:   return -1;

int if_handler_block(Pair subject) {
  if (case [0, int value] or [int value, 0] = subject) {
    value += 1;
    return value;
  }
  return -1;
}
// CHECK-LABEL: int if_handler_block(Pair subject) {
// CHECK:      if (case [0, int value] || [int value, 0] = subject) {
// CHECK-NEXT:   value += 1;
// CHECK-NEXT:   return value;
// CHECK-NEXT: }

int if_rest_of_the_condition(Pair subject, Single other) {
  if (case [int value, auto ...rest] = subject and case [int more] = other and value > more)
    return value + more;
  else
    return 0;
}
// CHECK-LABEL: int if_rest_of_the_condition(Pair subject, Single other) {
// CHECK:      if (case [int value, auto ...rest] = subject && case [int more] = other && value > more)
// CHECK-NEXT:   return value + more;
// CHECK-NEXT: else
// CHECK-NEXT:   return 0;

int while_handler(Pair subject) {
  int total = 0;
  while (case [0, int value] or [int value, 0] = subject) {
    total += value;
    break;
  }
  return total;
}
// CHECK-LABEL: int while_handler(Pair subject) {
// CHECK:      while (case [0, int value] || [int value, 0] = subject)
// CHECK-NEXT:   {
// CHECK-NEXT:     total += value;
// CHECK-NEXT:     break;
// CHECK-NEXT:   }

int for_handler_and_increment(Pair subject) {
  int total = 0;
  for (int step = 0; case [0, int value] or [int value, 0] = subject; step += value) {
    total += step;
    break;
  }
  return total;
}
// CHECK-LABEL: int for_handler_and_increment(Pair subject) {
// CHECK:      for (int step = 0; case [0, int value] || [int value, 0] = subject; step += value) {
// CHECK-NEXT:   total += step;
// CHECK-NEXT:   break;
// CHECK-NEXT: }

// A condition that is not expanded prints as it did.
int not_expanded(Pair subject) {
  if (case [0, int value] = subject)
    return value;
  return -1;
}
// CHECK-LABEL: int not_expanded(Pair subject) {
// CHECK:      if (case [0, int value] = subject)
// CHECK-NEXT:   return value;
