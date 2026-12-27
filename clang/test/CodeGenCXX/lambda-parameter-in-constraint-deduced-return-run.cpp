// RUN: %clangxx -std=c++20 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++20 -O2 %s -o %t
// RUN: %t

// See SemaTemplate/lambda-parameter-in-constraint-deduced-return.cpp: the generic
// lambda that the function declares is instantiated while a constraint is
// substituted, and what it reads at run time is the parameter of the function,
// not a parameter that belongs to no function.

template <class A, class P> int by_ref(A a, P pred) {
  auto l = [&](auto e) -> bool { return e == pred; };
  return l(a);
}
template <class A, class P> auto by_ref_deduced(A a, P pred) {
  auto l = [&](auto e) -> bool { return e == pred; };
  return l(a);
}
template <class A, class P> auto by_copy(A a, P pred) {
  auto l = [pred](auto e) { return e + pred; };
  auto m = [=](auto e) { return e * pred; };
  return l(a) * 100 + m(a);
}
template <class A, class P> auto nested(A a, P pred) {
  auto l = [&](auto e) { return [&](auto f) { return e * 100 + f * 10 + pred; }(a + 1); };
  return l(a);
}
template <class T> concept C1 = requires(T n) { by_ref_deduced(n, 7); };
template <class T> concept C2 = requires(T n) { by_copy(n, 7); };
template <class T> concept C3 = requires(T n) { nested(n, 7); };
static_assert(C1<int> && C2<int> && C3<int>);

int main() {
  if (!by_ref_deduced(7, 7) || by_ref_deduced(7, 8))
    return 1;
  if (!by_ref(7, 7) || by_ref(7, 8))
    return 2;
  if (by_copy(2, 3) != 5 * 100 + 6)
    return 3;
  if (nested(2, 5) != 2 * 100 + 3 * 10 + 5)
    return 4;
  return 0;
}
