// RUN: %clangxx -std=c++23 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++23 -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++20 -DUNTIL_CXX23 %s -o %t
// RUN: %t

// C++23 (P2718): the temporaries of the range live to the end of the loop. In a
// template they were destroyed before it when the type of the range does not
// depend on a template parameter.

int Live = 0;
struct R {
  int a[3];
  R(int n) : a{n, n + 1, n + 2} { ++Live; }
  ~R() { --Live; a[0] = a[1] = a[2] = 0; }
  const R &self() const { return *this; }
  const int *begin() const { return a; }
  const int *end() const { return a + 3; }
};
R make(int n) { return R(n); }

template <class T> int braces(T n) { int s = 0; for (int e : R{n}.self()) s += e * 10 + Live; return s; }
template <class T> int parentheses(T n) { int s = 0; for (int e : R(n).self()) s += e * 10 + Live; return s; }
template <class T> int call(T n) { int s = 0; for (int e : make(n).self()) s += e * 10 + Live; return s; }
template <class T> int not_dependent(T n) { int s = 0; for (int e : R(1).self()) s += e * 10 + Live; return s; }
template <class T> int dependent(int n) { int s = 0; for (int e : T(n).self()) s += e * 10 + Live; return s; }
int not_a_template(int n) { int s = 0; for (int e : R(n).self()) s += e * 10 + Live; return s; }

int main() {
#ifdef UNTIL_CXX23
  (void)call(1);
  return Live;
#else
  int Wanted = 63;
  if (not_a_template(1) != Wanted) return 1;
  if (braces(1) != Wanted) return 2;
  if (parentheses(1) != Wanted) return 3;
  if (call(1) != Wanted) return 4;
  if (not_dependent(1) != Wanted) return 5;
  if (dependent<R>(1) != Wanted) return 6;
  return Live;
#endif
}
