// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The type of a variable of a pattern can name the pack that a fold around the
// match expands.

template <class... T> int inFold(T... X) { return (0 + ... + match (X) -> int { case T Y => Y; }); }
template <class... T> int inLambda(T... X) { return [&] { return (0 + ... + match (X) -> int { case const T &Y => Y; }); }(); }
template <class... T> int ofLambda(T... X) { return (0 + ... + [&] { return match (X) -> int { case T Y => Y; }; }()); }
template <class... T> int sizes() { return (0 + ... + match (T(1)) -> int { case T Y => (int)sizeof(Y); }); }
// The variadic lambda is in a template or in a generic lambda.
template <class U> int inDo(U u) { return [=]<class... T>(T... x) { return (0 + ... + do -> int { T m = x; using Q = T; Q k = 1; do_return m * k; }); }(u, u + 1); }
template <class U> int inDoOfArm(U u) { return [=]<class... T>(T... x) { return (0 + ... + match (x) -> int { case T y => do -> int { T m = y; do_return m; }; }); }(u, u + 1); }
int inGuard(int n) { return [](auto u) { return []<class... T>(T... x) { return (0 + ... + match (x) -> int { case T y if (T m = y; m > 0) => y; case _ => 0; }); }(u, u + 1); }(n); }
int onlyInType(int n) { return [](auto u) { return []<class... T>(T... x) { return (0 + ... + do -> int { T m = 1; do_return m; }); }(u, u, u); }(n); }
int main() {
  if (inDo(1) != 3 || inDoOfArm(1) != 3 || inGuard(1) != 3 || onlyInType(1) != 3) return 1;
  return !(inFold(1, 2L) == 3 && inLambda(1, 2L) == 3 && ofLambda(1, 2L) == 3 && sizes<int, char, long long>() == 13);
}
