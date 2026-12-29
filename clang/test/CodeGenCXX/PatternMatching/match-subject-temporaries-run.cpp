// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// A temporary in the subject of a match lives as long as the match, also one
// that is the operand of a comma or of a cast to void, as in the range of a
// loop. One in a statement in the subject (the body of a do-expression) lives
// until the end of the full-expression that it is in.
extern "C" int printf(const char *, ...); extern "C" int strcmp(const char *, const char *); extern "C" int sprintf(char *, const char *, ...); extern "C" unsigned long strlen(const char *);
char b[400]; int bad;
#define P(...) sprintf(b + strlen(b), __VA_ARGS__)
struct S { int v; S(int v) : v(v) { P("+%d ", v); } S(const S &o) : v(o.v) { P("c%d ", v); } ~S() { P("~%d ", v); } const S &self() const { return *this; } operator int() const { return v; } };
struct [[nodiscard]] N { int v; N(int v, const S &s = S(9)) : v(v) { P("+n%d ", v); } ~N() { P("~n%d ", v); } };
S mk(int v, const S &d = S(8)) { return S(v); }
int use(int s) { P("use%d ", s); return 1; }
void eq(int l, const char *w) { if (strcmp(b, w)) { printf("%d: %s\n   not %s\n", l, b, w); bad = 1; } b[0] = 0; }
template <class T> void t(T n) { b[0] = 0;
  match ((T(7), 1)) { case int s => use(s); }; eq(__LINE__, "+7 use1 ~7 ");
  match ((T(7), T(1))) { case const T &s => use(s); }; eq(__LINE__, "+7 +1 use1 ~1 ~7 ");
  match ((void(T(7)), T(1).self())) { case const T &s => use(s); }; eq(__LINE__, "+7 +1 use1 ~1 ~7 ");
}
int f(const S &s) { return s.v; }
void statements() {
  match (do { f(S(7)); do_return 1; }) { case int s => use(s); }; eq(1, "+7 ~7 use1 ");
  match (do { mk(7); do_return 1; }) { case int s => use(s); }; eq(2, "+8 +7 ~7 ~8 use1 ");
  match (do { do_return f(S(7)); }) { case int s => use(s); }; eq(3, "+7 ~7 use7 ");
  match (do { do_return mk(7); }) { case const S &s => use(s); }; eq(4, "+8 +7 ~8 use7 ~7 ");
  match (do { int k = f(S(7)); do_return k; }) { case int s => use(s); }; eq(5, "+7 ~7 use7 ");
  match (do { if (f(S(7)) == 7) P("in "); do_return 1; }) { case int s => use(s); }; eq(6, "+7 ~7 in use1 ");
  match (do { const S &r = S(7); f(r); do_return 1; }) { case int s => use(s); }; eq(7, "+7 ~7 use1 ");
  match (do { S(7), 1; do_return S(7), 1; }) { case int s => use(s); }; eq(8, "+7 ~7 +7 ~7 use1 ");
  if (case int s = do { do_return f(S(7)); }) use(s); eq(11, "+7 ~7 use7 ");
  int z = do { do_return f(S(7)); } + use(3); eq(12, "+7 ~7 use3 ");
  for (int i : do -> int (&)[1] { static int a[1]; f(S(7)); do_return a; }) use(1); eq(13, "+7 ~7 use1 ");
  for (int i : do -> int (&)[1] { static int a[1]; mk(7); do_return a; }) use(1); eq(14, "+8 +7 ~7 ~8 use1 ");
}
struct Rg { int a[2] = {1, 2}; Rg(const S &s) { P("R%d ", s.v); } ~Rg() { P("~R "); } const int *begin() const { return a; } const int *end() const { return a + 2; } };
struct Pr { int a, b; };
Pr pr(const S &s) { return {s.v, 1}; }
const S &keep(const S &s) { return s; }
void operands() {
  for (int i : do { do_return Rg(S(7)); }) use(i); eq(21, "+7 R7 ~7 use1 use2 ~R ");
  for (int i : (f(S(7)), Rg(S(6)))) use(i); eq(22, "+7 +6 R6 use1 use2 ~R ~6 ~7 ");
  template for (int i : do { do_return pr(S(7)); }) { use(i); } eq(24, "+7 ~7 use7 use1 ");
  { auto &&[a, b] = do { do_return pr(S(7)); }; use(b); } eq(25, "+7 ~7 use1 ");
  { const S &r = do { f(S(6)); do_return S(7); }; use(r); } eq(26, "+6 ~6 +7 use7 ~7 ");
  match (do { do_return pr(S(7)); }) { case [int a, int b] => use(a); }; eq(27, "+7 ~7 use7 ");
  match (do { do_return pr(S(7)); }, f(S(6))) { case [[int a, _], int b] => use(b); }; eq(28, "+7 ~7 +6 use6 ~6 ");
  match (f(S(6)) + do { do_return f(S(7)); }) { case int s => use(s); }; eq(29, "+6 +7 ~7 use13 ~6 ");
  match (keep(S(6)).v + do { do_return f(S(7)); }) { case int s => use(s); }; eq(30, "+6 +7 ~7 use13 ~6 ");
  match (match (keep(S(6))) -> const S & { case const S &s => s; }) { case const S &s => use(s); }; eq(31, "+6 use6 ~6 ");
  match (do -> const S & { static S q(3); do_return match (keep(S(6))) -> const S & { case _ => q; }; }) { case const S &s => use(s); }; eq(32, "+3 +6 ~6 use3 ");
  match (mk(2).v + do { do_return mk(3).v; }) { case int s => use(s); }; eq(33, "+8 +2 +8 +3 ~3 ~8 use5 ~2 ~8 ");
  if (case [int a, _] = do { do_return pr(S(7)); }) use(a); eq(34, "+7 ~7 use7 ");
  match (({ f(S(7)); 1; })) { case int s => use(s); }; eq(36, "+7 ~7 use1 ");
  match (({ f(S(7)); })) { case int s => use(s); }; eq(37, "+7 ~7 use7 ");
  match ([](const S &s = S(7)) { return s.v; }() + do { do_return [](const S &s = S(5)) { return s.v; }(); }) { case int s => use(s); }; eq(38, "+7 +5 ~5 use12 ~7 ");
}
int main() {
  match ((S(7), 1)) { case int s => use(s); }; eq(__LINE__, "+7 use1 ~7 ");
  match (((void)S(7), 1)) { case int s => use(s); }; eq(__LINE__, "+7 use1 ~7 ");
  match ((void(S(7)), 1)) { case int s => use(s); }; eq(__LINE__, "+7 use1 ~7 ");
  match ((static_cast<void>(S(7)), 1)) { case int s => use(s); }; eq(__LINE__, "+7 use1 ~7 ");
  match ((S(7), S(1))) { case const S &s => use(s); }; eq(__LINE__, "+7 +1 use1 ~1 ~7 ");
  match ((S(5), S(6), S(1))) { case const S &s => use(s); }; eq(__LINE__, "+5 +6 +1 use1 ~1 ~6 ~5 ");
  match ((S(5), (S(6), S(1)).self())) { case const S &s => use(s); }; eq(__LINE__, "+5 +6 +1 use1 ~1 ~6 ~5 ");
  match ((mk(7), 1)) { case int s => use(s); }; eq(__LINE__, "+8 +7 use1 ~7 ~8 ");
  match ((mk(7), mk(1))) { case const S &s => use(s); }; eq(__LINE__, "+8 +7 +8 +1 use1 ~1 ~8 ~7 ~8 ");
  match (((void)N(7), 1)) { case int s => use(s); }; eq(__LINE__, "+9 +n7 use1 ~n7 ~9 ");
  match ((S(7), 1), (S(6), 2)) { case [int s, int k] => use(s + k); }; eq(__LINE__, "+7 +6 use3 ~6 ~7 ");
  use(match ((S(7), S(1))) -> const S & { case const S &s => s; }); eq(__LINE__, "+7 +1 use1 ~1 ~7 ");
  if (case int s = (S(7), 1)) { use(s); } eq(__LINE__, "+7 use1 ~7 ");
  if (case 2 = (S(7), 1)) use(1); else use(2); eq(__LINE__, "+7 use2 ~7 ");
  while (case int s = (S(7), 1)) { use(s); break; } eq(__LINE__, "+7 use1 ~7 ");
  match (true ? (S(7), 1) : (S(6), 2)) { case int s => use(s); }; eq(__LINE__, "+7 use1 ~7 ");
  match ((S(7), true) && (S(6), true)) { case bool s => use(s); }; eq(__LINE__, "+7 +6 use1 ~6 ~7 ");
  match ([] { return S(7), 1; }()) { case int s => use(s); }; eq(__LINE__, "+7 ~7 use1 ");
  match (do { S(7), 1; do_return S(7), 1; }) { case int s => use(s); }; eq(__LINE__, "+7 ~7 +7 ~7 use1 ");
  t<S>(S(3)); b[0] = 0;
  statements(); operands();
  return bad;
}
