// RUN: %check_clang_tidy -std=c++26-or-later %s abseil-unchecked-statusor-access %t

// There is no `absl::Status` in this file.

struct P { int a, b; };
struct D : P {};
void sink(int);

void f(P p) {
  template for (auto e : p) { sink(e); }
}

void g(D d) {
  template for (auto e : {D{}, d}) { D c = e; sink(c.a); }
}
