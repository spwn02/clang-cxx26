// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The objects that the range of an expansion statement creates end with the
// statement, on each of the ways out of it, and those of a range or an element
// that a template has live as long as those outside a template.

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
struct Two { int A, B; };
Two two(const D &X) { return {X.V, 2}; }
struct Ref { const D &A; int B; };
Ref ref(const D &X) { return {X, 2}; }
struct Range {
  D X; int A[2] = {1, 2};
  Range(const D &Y) : X(Y.V + 2) {}
  const int *begin() const { return A; }
  const int *end() const { return A + 2; }
};
int value(const D &X) { return X.V; }
int value(int I) { return I; }
void nested() {
  template for (int I : two(match (match (D(1)) -> D { case const D &X => D(2); }) -> D { case const D &X => D(3); })) { tell('i', I); break; }
  tell('e', 0);
}
void inLoop() {
  for (int K = 0; K < 2; ++K) {
    template for (int I : two(match (D(1)) -> D { case const D &X => D(2); })) { tell('i', I); }
    tell('e', K);
  }
}
void inSwitch(int K) {
  switch (K) { case 0: template for (int I : two(match (D(1)) -> D { case const D &X => D(2); })) { tell('i', I); } case 1: tell('e', 0); }
}
int returned() {
  for (;;) template for (int I : two(match (D(1)) -> D { case const D &X => D(2); })) { return I; }
}
void thrown() {
  try { template for (int I : two(match (D(1)) -> D { case const D &X => D(2); })) { throw I; } } catch (int I) { tell('t', I); }
}
template <class T> void ofTemplate(T Y) {
  template for (const auto &I : ref(match (D(Y)) -> const D & { case const D &X => X; })) { tell('i', value(I)); }
  tell('e', 0);
}
template <class T> void loopOfTemplate(T Y) {
  for (int I : Range(match (D(Y)) -> const D & { case const D &X => X; })) tell('i', I);
  tell('e', 0);
}
int main() {
  nested(); expect("nested", "+1+2+3i3~3~2~1e0");
  inLoop(); expect("inLoop", "+1+2i2i2~2~1e0+1+2i2i2~2~1e1");
  inSwitch(0); expect("inSwitch 0", "+1+2i2i2~2~1e0");
  inSwitch(1); expect("inSwitch 1", "e0");
  returned(); expect("returned", "+1+2~2~1");
  thrown(); expect("thrown", "+1+2~2~1t2");
  ofTemplate(1); expect("ofTemplate", "+1i1i2~1e0");
  loopOfTemplate(1); expect("loopOfTemplate", "+1+3i1i2~3~1e0");
  [](auto Y) { template for (int I : {value(match (D(Y)) -> D { case const D &X => D(2); }), 5}) { tell('i', I); } }(1);
  expect("element", "+1+2i2~2~1i5");
  return Failures;
}
