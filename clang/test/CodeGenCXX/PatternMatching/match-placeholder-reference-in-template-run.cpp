// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t

// `auto &x` and `const auto &x` apply to an lvalue, or to an rvalue that is
// const or not volatile: which one is known when the template is instantiated.
// The arm after such an arm was reported as redundant in the template.

template <class T> T &&forward(T &t) { return static_cast<T &&>(t); }
template <class T> int reference(T &&t) {
  return match (forward<T>(t)) -> int { case auto &x => 1; case auto &&x => 2; };
}
template <class T> int reference_and_wildcard(T &&t) {
  return match (forward<T>(t)) -> int { case auto &x => 1; case _ => 2; };
}
template <class T> int rvalue_reference(T &&t) {
  return match (forward<T>(t)) -> int { case const auto &&x => 1; case _ => 2; };
}

int main() {
  int n = 0;
  const int c = 0;
  if (reference(n) != 1 || reference(3) != 2)
    return 1;
  if (reference_and_wildcard(n) != 1 || reference_and_wildcard(c) != 1 ||
      reference_and_wildcard(3) != 2)
    return 2;
  if (rvalue_reference(n) != 2 || rvalue_reference(3) != 1)
    return 3;
  return 0;
}
