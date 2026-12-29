// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A temporary that a default argument or a default member initializer creates in
// the subject of a condition lives as long as the subject, also in the else
// branch, and a jump out of a match in the initializer of an aggregate destroys
// the elements in front of it.

extern "C" int printf(const char *, ...);
extern "C" int strcmp(const char *, const char *);
char Log[200];
int N, Failures;
void tell(char Kind, int V) { Log[N++] = Kind; Log[N++] = '0' + V; Log[N] = 0; }
void expect(const char *Name, const char *Expected) {
  if (strcmp(Log, Expected)) { printf("%s: %s, not %s\n", Name, Log, Expected); ++Failures; }
  Log[N = 0] = 0;
}
struct D {
  int V;
  D(int V) : V(V) { tell('+', V); }
  D(const D &O) : V(O.V) { tell('c', V); }
  ~D() { tell('~', V); V = 9; }
};
const D &second(const D &, const D &X = D(7)) { return X; }
struct Two { D A, B; };
const D *Seen;
void inElse(const D &Z) {
  if (case const D &Q = second(Z) and (Seen = &Q, false)) tell('i', Q.V); else tell('e', Seen->V);
}
void ofMatch(const D &Z) {
  if (case const D &Q = match (second(Z)) -> const D & { case const D &X => X; } and (Seen = &Q, false)) tell('i', Q.V); else tell('e', Seen->V);
}
void jumpOut(int K) {
  {
    D Y(4);
    Two X{D(3), match (D(1)) -> D { case _ => ({ if (K) goto Out; D(2); }); }};
    tell('i', 0);
  }
  tell('e', 0);
  return;
Out:
  tell('o', 0);
}
void alwaysJumpsOut() {
  { Two X{D(3), match (D(1)) -> D { case _ => goto Out; }}; tell('i', 0); }
Out:
  tell('o', 0);
}
int main() {
  {
    D Z(5); expect("start", "+5");
    inElse(Z); expect("inElse", "+7e7~7");
    ofMatch(Z); expect("ofMatch", "+7e7~7");
  }
  expect("end", "~5");
  jumpOut(0); expect("jumpOut 0", "+4+3+1+2~1i0~2~3~4e0");
  jumpOut(1); expect("jumpOut 1", "+4+3+1~1~3~4o0");
  alwaysJumpsOut(); expect("alwaysJumpsOut", "+3+1~1~3o0");
  return Failures;
}
