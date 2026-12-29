// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The place that a default argument tells is where the initializer that has the
// match is used, for each part of the match, and an object that the subject and
// an arm create with one default member initializer is another one each time.

constexpr int line(int L = __builtin_LINE()) { return L; }
struct Place { int K = line(); };
struct P { int A, B; };
int ofObject(int L = match (Place{}.K > 5) -> int { case true => Place{}.K; case false => -Place{}.K; }) { return L; }
int ofAggregate(int L = match (P{line(), 0}) -> int { case P V => V.A; }) { return L; }
int ofBindings(int L = match (P{line(), 0}) -> int { case [auto V, 0] or [0, auto V] => V; case _ => -1; }) { return L; }
template <class T> int ofTemplate(T, int L = match (P{line(), 0}) -> int { case P V => V.A; }) { return L; }
template <class T> int variableOfTemplate(T, int L = match (1) -> int { case int V => V * line(); }) { return L; }
template <class T> struct Member { int M = match (1) -> int { case int V => line() * V; }; };
// A match that is a part of the initializer, and a constructor's default argument.
struct W { int V; constexpr W(int V = __builtin_LINE()) : V(V) {} };
constexpr int same(int X) { return X; }
int inAggregate(int L = P{match (line()) -> int { case int V => V; }, 0}.A) { return L; }
int ofConstructor(int L = match (P{W().V, 0}) -> int { case P V => V.A; }) { return L; }
int ofArgument(int L = match (same(W().V)) -> int { case int V => V; }) { return L; }
int ofConditional(int L = match (1 ? W().V : 0) -> int { case int V => V; }) { return L; }
int memberOfMatch(int L = match (line()) -> P { case int V => P{V, 0}; }.A) { return L; }
constexpr int Constant = match (Place{4}.K) -> int { case 3 => 1; case 4 => 2; case _ => 0; };
static_assert(Constant == 2);
static_assert(match (Place{}.K) -> bool { case 3 => false; case _ => Place{}.K == __LINE__; });
int main() {
#line 100
  bool Ok = ofObject() == 100 && ofAggregate() == 100 && ofBindings() == 100 && ofTemplate(1) == 100 && variableOfTemplate(1) == 100 && Member<int>{}.M == 100;
#line 200
  Ok = Ok && inAggregate() == 200 && ofConstructor() == 200 && ofArgument() == 200 && ofConditional() == 200 && memberOfMatch() == 200;
  return !Ok;
}
