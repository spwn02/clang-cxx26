// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A match with an or-pattern that declares a variable, in a generic lambda of
// a function template, as an operand of an operator. The match that the
// instantiation of the function template makes of it (the arms of the lambda
// are kept for the instantiation of the lambda: the alternatives of the
// or-pattern are not chosen yet) had its value evaluated for the overflow
// check of the operator, which asserted ("expected decomposition pattern
// state") in the evaluator. The values are computed by hand: with P{3, 1} the
// first alternative `[1, int a]` does not match (3 != 1) and the second binds
// a = 3.
struct P { int a, b; };

template <class T> int sum() {
  return [](auto) {
    return 5 + match (P{3, 1}) -> int {
      case [1, int a] or [int a, 1] => a;
      case _ => 7;
    };
  }(0);
}

template <class T> int product() {
  return [](auto w) {
    return match (P{3, 1}) -> int {
             case [1, int a] or [int a, 1] => a;
             case _ => 7;
           } * w;
  }(4);
}

template <class T> int shifted() {
  return [](auto) {
    return 1 << match (P{1, 3}) -> int {
             case [1, int a] or [int a, 1] => a;
             case _ => 7;
           };
  }(0);
}

template <class T> int negated() {
  return [](auto) {
    return -match (P{2, 1}) -> int {
              case [1, int a] or [int a, 1] => a;
              case _ => 7;
            } - 1;
  }(0);
}

template <class T> bool compared() {
  return [](auto) {
    return match (P{0, 0}) -> int {
             case [1, int a] or [int a, 1] => a;
             case _ => 7;
           } == 7;
  }(0);
}

template <class T> int selected() {
  return [](auto w) {
    return w > 0 ? match (P{3, 1}) -> int {
                     case [1, int a] or [int a, 1] => a + w;
                     case _ => 7;
                   }
                 : 0;
  }(10);
}

int main() {
  if (sum<int>() != 8)
    return 1;
  if (product<int>() != 12)
    return 2;
  if (shifted<int>() != 8)
    return 3;
  if (negated<int>() != -3)
    return 4;
  if (!compared<int>())
    return 5;
  if (selected<int>() != 13)
    return 6;
  return 0;
}
