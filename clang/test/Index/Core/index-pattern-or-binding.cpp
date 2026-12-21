// RUN: c-index-test core -print-source-symbols -include-locals -- %s -std=c++29 | FileCheck %s

// A variable that a pattern declares is defined once, where it is written
// (C++29, P2688). An or-pattern has a binding for the code after it, which is at
// the position of the variable of the first alternative: it is not a second
// definition of the name. A statement whose condition selects between
// alternatives keeps its handler, and the rest of its condition, in the
// instantiations of the condition: the references in them are indexed.

struct Pair { int first; int second; };
struct Single { int first; };

int if_or(Pair subject) {
  if (case [0, int value] or [int value, 0] = subject)
    return value;
  return 0;
}
// CHECK: [[@LINE-4]]:20 | variable(local)/C | value | [[if_or_value:c:.*@value]] | {{.*}} | Def,RelCont | rel: 1
// CHECK-NOT: [[@LINE-5]]:20 | variable(local)/C | value
// CHECK: [[@LINE-6]]:35 | variable(local)/C | value | {{.*}} | Def,RelCont | rel: 1
// CHECK-NOT: [[@LINE-7]]:35 | variable(local)/C | value
// CHECK: [[@LINE-7]]:12 | variable(local)/C | value | [[if_or_value]] | {{.*}} | Ref,Read,RelCont | rel: 1

int if_or_rest_of_the_condition(Pair subject, Single other) {
  if (case [int value, auto ...rest] = subject and case [int more] = other and value > more)
    return value + more;
  return 0;
}
// CHECK: [[@LINE-4]]:17 | variable(local)/C | value | [[rest_value:c:.*@value]] | {{.*}} | Def,RelCont | rel: 1
// CHECK: [[@LINE-5]]:62 | variable(local)/C | more | [[rest_more:c:.*@more]] | {{.*}} | Def,RelCont | rel: 1
// CHECK: [[@LINE-6]]:80 | variable(local)/C | value | [[rest_value]] | {{.*}} | Ref,Read,RelCont | rel: 1
// CHECK: [[@LINE-7]]:88 | variable(local)/C | more | [[rest_more]] | {{.*}} | Ref,Read,RelCont | rel: 1
// CHECK: [[@LINE-7]]:12 | variable(local)/C | value | [[rest_value]] | {{.*}} | Ref,Read,RelCont | rel: 1
// CHECK: [[@LINE-8]]:20 | variable(local)/C | more | [[rest_more]] | {{.*}} | Ref,Read,RelCont | rel: 1

int while_or(Pair subject) {
  int total = 0;
  while (case [0, int value] or [int value, 0] = subject) {
    total += value;
    subject = {1, 1};
  }
  return total;
}
// CHECK: [[@LINE-7]]:7 | variable(local)/C | total | [[total:c:.*@total]] | {{.*}} | Def,RelCont | rel: 1
// CHECK: [[@LINE-7]]:23 | variable(local)/C | value | [[while_value:c:.*@value]] | {{.*}} | Def,RelCont | rel: 1
// CHECK-NOT: [[@LINE-8]]:23 | variable(local)/C | value
// CHECK: [[@LINE-9]]:38 | variable(local)/C | value | {{.*}} | Def,RelCont | rel: 1
// CHECK: [[@LINE-9]]:5 | variable(local)/C | total | [[total]] | {{.*}} | Ref,Read,Writ,RelCont | rel: 1
// CHECK: [[@LINE-10]]:14 | variable(local)/C | value | [[while_value]] | {{.*}} | Ref,Read,RelCont | rel: 1

int match_or(Pair subject) {
  return match (subject) {
    case [0, int value] or [int value, 0] => value;
    case _ => 0;
  };
}
// CHECK: [[@LINE-4]]:18 | variable(local)/C | value | [[match_value:c:.*@value]] | {{.*}} | Def,RelCont | rel: 1
// CHECK-NOT: [[@LINE-5]]:18 | variable(local)/C | value
// CHECK: [[@LINE-6]]:33 | variable(local)/C | value | {{.*}} | Def,RelCont | rel: 1
// CHECK-NOT: [[@LINE-7]]:33 | variable(local)/C | value
// CHECK: [[@LINE-8]]:46 | variable(local)/C | value | [[match_value]] | {{.*}} | Ref,RelCont | rel: 1
