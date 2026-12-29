// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t

// The variable that holds the subject of the inner match is declared once, not
// by each arm of the outer one.
constexpr int one(int V = 1) { return V; }
int main() {
  int A = match (match (one()) -> int { case _ => 2; }) -> int { case int V if (V == 7) => 4; case int V => V + 1; };
  int B = match (match (one()) -> int { case int V => V + 1; }) -> int { case 7 => 4; case int V => V + 1; };
  match (match (one()) -> int { case _ => 2; }) { case int V if (V == 7) => { return 1; } case int V => { A += V; } }
  constexpr int C = match (match (one()) -> int { case _ => 2; }) -> int { case int V if (V == 7) => 4; case int V => V + 1; };
  return !(A == 5 && B == 3 && C == 3);
}
