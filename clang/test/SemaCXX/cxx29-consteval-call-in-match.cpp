// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The arms and the subject of a match in an argument of a consteval function
// are part of the call: what is not a constant on its own there is not an error
// (it was one: "call to consteval function 'id' is not a constant expression").

consteval int id(int x) { return x; }
consteval int two(int a, int b) { return a * 10 + b; }
struct P { int a, b; };
struct C {
  int v;
  consteval C(int v) : v(v) {}
  constexpr int get() const { return v; }
};
constexpr P p{5, 3};

int arm() { return id(match (5) -> int { case int v => id(v); }); }
int arm_with_object() { return id(match (5) -> int { case int v => C(v).get(); }); }
int structured() { return id(match (p) -> int { case [int v, _] => id(v); }); }
int or_pattern() { return id(match (p) -> int { case [int v, 3] or [3, int v] => id(v); case _ => 1; }); }
int pack() { return id(match (p) -> int { case [auto... v] => id((v + ...)); }); }
int nested() { return id(match (5) -> int { case int v => match (v) { case int y => id(y); }; }); }
int subject() { return id(match (id(5)) -> int { case int v => id(v); }); }
int operands() { return two(match (5) -> int { case int v => id(v); }, match (6) -> int { case int v => id(v); }); }
int test() { return id(match (id(5), case int v) ? 7 : 8); }
int constructor() { return C(match (5) -> int { case int v => id(v); }).get(); }

template <class T> int in_template(T t) { return id(match (5) -> int { case T v => id(v); }); }
template int in_template(int);
int default_argument(int n = id(match (5) -> int { case int v => id(v); })) { return n; }
int use_default_argument() { return default_argument(); }
struct Member { int n = id(match (5) -> int { case int v => id(v); }); };
Member member;
constexpr int variable = id(match (5) -> int { case int v => id(v); });
static_assert(variable == 5);
static_assert(two(match (5) -> int { case int v => id(v); }, match (p) -> int { case [_, int w] => id(w); }) == 53);

// Without the call around it, an arm is evaluated on its own, as everywhere.
int not_constant(int n) {
  return match (n) -> int {
    case int v => // expected-note {{declared here}}
        id(v); // expected-error {{call to consteval function 'id' is not a constant expression}} \
               // expected-note {{read of non-const variable}}
  };
}
