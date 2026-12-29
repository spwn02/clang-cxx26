// RUN: %clangxx -std=c++29 %s -o %t && %t

// A function called in a match in a default argument or a default member
// initializer has a default argument that tells the place where the outer one
// is used.

struct L {
  int N;
  static consteval L current(int Line = __builtin_LINE()) { return L{Line}; }
};
constexpr int line(L Where = L::current()) { return Where.N; }

int arm(int N = match (0) { case _ => line(); }) { return N; }
int subject(int N = match (line()) { case int V => V; }) { return N; }
int direct(int N = match (L::current().N) { case int V => V; }) { return N; }
int guard(int N = match (0) {
            case int V if (V < line()) => line();
            case _ => 0;
          }) { return N; }
int nested(int N = match (match (0) { case _ => line(); }) {
             case int V => V;
           }) { return N; }
template <class T> int inTemplate(T N = match (0) { case _ => line(); }) {
  return N;
}
struct A {
  int M = match (0) { case _ => line(); };
  int N = line();
};

int main() {
#line 100
  bool Same = arm() == 100 && subject() == 100 && direct() == 100 && guard() == 100 && nested() == 100 && inTemplate<int>() == 100;
#line 200
  A O{};
  return !(Same && O.M == 200 && O.N == 200);
}
