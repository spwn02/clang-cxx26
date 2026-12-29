// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A match in a constant expression in a function: the variables that its
// init-statement and the conditions of its guards declare, and the objects with
// a destructor that it creates, are those of the evaluation.

struct P { int a, b; };
struct L {
  int v;
  constexpr L(int v) : v(v) {}
  constexpr ~L() { v = 0; }
};
constexpr int triangle(int n) {
  return match (int q = n; q) { case 0 => 0; case _ => q + triangle(q - 1); };
}

void init_statement() {
  static_assert(match (int q = 4; q) { case 4 => true; case _ => false; });
  static_assert(match (int q = 4; ++q) { case 5 => q == 5; case _ => false; });
  static_assert(match (int a = 1, b = 2; a + b) {
    case 3 => a == 1 && b == 2;
    case _ => false;
  });
  static_assert(match (auto [x, y] = P{4, 5}; x) { case 4 => y == 5; case _ => false; });
  static_assert(match (int q[] = {1, 2, 3}; q[1]) { case 2 => q[2] == 3; case _ => false; });
  static_assert(match (int &&r = 4; r) { case 4 => true; case _ => false; });
  static_assert(match (int a = 1; a) {
    case 1 => match (int b = a + 1; b) { case 2 => a + b == 3; case _ => false; };
    case _ => false;
  });
  static_assert(match (int q = 4; q) {
    case 4 => [&] { return ++q == 5; }() && q == 5;
    case _ => false;
  });
  static_assert(match (int q = triangle(3); q) { case 6 => triangle(q) == 21; case _ => false; });
  constexpr int v = match (int q = 4; q) { case 4 => q + 1; case _ => 0; };
  static_assert(v == 5);
  if constexpr (match (int q = 4; q) { case 4 => true; case _ => false; }) {
  }
  int array[match (int q = 4; q) { case 4 => 3; case _ => 1; }];
  static_assert(sizeof(array) == 3 * sizeof(int));
  enum { E = match (int q = 4; q) { case 4 => 7; case _ => 0; } };
  static_assert(E == 7);
}

void guard() {
  static_assert(match (4) { case int k if (int j = k + 1; j == 5) => j == 5; case _ => false; });
  static_assert(match (4) { case int k if (int j = k - 3) => j == 1; case _ => false; });
}

template <class T> int in_template(T t)
  requires(match (int q = sizeof(T); q) { case sizeof(int) => true; case _ => false; })
{
  static_assert(match (int q = sizeof(T); q) { case sizeof(int) => true; case _ => false; });
  static_assert(match (T(4)) { case auto l => l == 4; });
  return 1;
}
template <class T> void noexcept_specifier(T)
    noexcept(match (int q = sizeof(T); q) { case sizeof(int) => true; case _ => false; });
static_assert(noexcept(noexcept_specifier(1)));
int x = in_template(1);

// Objects with a destructor.
static_assert(match (L q{4}; q.v) { case 4 => q.v == 4; case _ => false; });
void destructor() {
  static_assert(match (L q{4}; q.v) { case 4 => q.v == 4; case _ => false; });
  static_assert(match (L(4)) { case auto l => l.v == 4; });
  static_assert(match (L(4)) { case auto &&l => l.v == 4; });
  static_assert(match (4) { case int k if (L l(k); l.v == 4) => l.v == 4; case _ => false; });
  if constexpr (match (L(4)) { case auto l => l.v == 4; }) {
  }
}

// What is not constant is still told.
void runtime(int z) { // expected-note {{declared here}}
  static_assert(match (int q = z; q) { case 4 => true; case _ => false; }); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{function parameter 'z' with unknown value cannot be used in a constant expression}}
  static_assert(match (int q; q) { case 4 => true; case _ => false; }); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{read of uninitialized object is not allowed in a constant expression}}
}
