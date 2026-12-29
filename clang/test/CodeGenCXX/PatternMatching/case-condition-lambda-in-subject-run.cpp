// RUN: %clangxx -std=c++29 %s -o %t && %t

struct P { int A, B; };

// The subject is not a part of what is made for each alternative.
int lambdaInSubject() {
  if (case [0, auto V] or [auto V, 0] = [] { return P{0, 4}; }())
    return V;
  return 0;
}
int lambdaInRange() {
  P Ps[] = {{0, 1}, {2, 0}};
  int N = 0;
  for (case [0, auto V] or [auto V, 0] : [&]() -> P (&)[2] { return Ps; }())
    N += V;
  return N;
}

int main() { return !(lambdaInSubject() == 4 && lambdaInRange() == 3); }
