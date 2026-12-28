// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// A local class that the body of a variable template that is a member of a
// class template declares names the parameters of every template that the
// variable is a member of, and not only the innermost: each specialization of
// the class template and of the member has a class of its own, with the
// arguments of both. The values differ for each combination (the sizes of the
// arguments, the template arguments that are not types), so that a class that
// was made for another combination reads wrong.

// CHECK: ok

extern "C" int printf(const char *, ...);
struct C1 { char c[1]; }; struct C2 { char c[2]; }; struct C3 { char c[3]; }; struct C5 { char c[5]; }; struct C7 { char c[7]; };
int bad = 0;
#define EXPECT(e, want) do { int got_ = (e); if (got_ != (want)) { printf("BAD line %d: %d != %d\n", __LINE__, got_, (want)); bad = 1; } } while (0)

// 1. member variable template of a class template: outer T and inner U
template <class T> struct A1 {
  template <class U> static inline int v = do { struct M { int g() const { return sizeof(T) * 100 + sizeof(U); } }; do_return M{}.g(); };
};
// 2. NTTP at both levels
template <int N> struct A2 {
  template <int K> static inline int v = do { struct M { int g() const { return N * 100 + K; } }; do_return M{}.g(); };
};
// 3. partial specialization of the member template
template <class T> struct A3 {
  template <class U> static inline int v = 0;
  template <class U> static inline int v<U *> = do { struct M { int g() const { return sizeof(T) * 100 + sizeof(U); } }; do_return M{}.g(); };
};
// 4. match + do
template <class T> struct A4 {
  template <class U> static inline int v = match (sizeof(U)) -> int { case 99 => 0; case _ => do { struct M { int g() const { return sizeof(T) * 100 + sizeof(U); } }; do_return M{}.g(); }; };
};
// 5. member of a member
template <class T> struct A5 {
  struct In { template <class U> static inline int v = do { struct M { int g() const { return sizeof(T) * 100 + sizeof(U); } }; do_return M{}.g(); }; };
};
// 6. member class template with a static member variable template
template <class T> struct A6 {
  template <class W> struct In { template <class U> static inline int v = do { struct M { int g() const { return sizeof(T) * 10000 + sizeof(W) * 100 + sizeof(U); } }; do_return M{}.g(); }; };
};
// 7. explicit specialization of the class template, owner is a specialization
template <class T> struct A7 {
  template <class U> static inline int v = do { struct M { int g() const { return 1; } }; do_return M{}.g(); };
};
template <> struct A7<C7> {
  template <class U> static inline int v = do { struct M { int g() const { return sizeof(U) + 700; } }; do_return M{}.g(); };
};
// 8. class template partial specialization
template <class T> struct A8 { template <class U> static inline int v = 0; };
template <class T> struct A8<T *> {
  template <class U> static inline int v = do { struct M { int g() const { return sizeof(T) * 100 + sizeof(U); } }; do_return M{}.g(); };
};
// 9. variadic outer pack
template <class... T> struct A9 {
  template <class U> static inline int v = do { struct M { int g() const { return sizeof...(T) * 100 + sizeof(U); } }; do_return M{}.g(); };
};
// 10. non-inline member var template (constexpr) of class template
template <class T> struct A10 {
  template <class U> static constexpr int v = do { struct M { constexpr int g() const { return sizeof(T) * 100 + sizeof(U); } }; do_return M{}.g(); };
};
// 11. generic lambda in body naming outer
template <class T> struct A11 {
  template <class U> static inline int v = do { struct M { int g() const { return [](auto x) { return sizeof(T) * 100 + sizeof(U) + x; }(0); } }; do_return M{}.g(); };
};
// 12. namespace-scope variable template with NTTP + type (single level) for control
template <class T, int N> inline int v12 = do { struct M { int g() const { return sizeof(T) * 100 + N; } }; do_return M{}.g(); };

int main() {
  EXPECT((A1<C1>::v<C2>), 102); EXPECT((A1<C3>::v<C5>), 305); EXPECT((A1<C5>::v<C1>), 501); EXPECT((A1<C2>::v<C2>), 202);
  EXPECT((A2<1>::v<2>), 102); EXPECT((A2<3>::v<5>), 305); EXPECT((A2<5>::v<1>), 501);
  EXPECT((A3<C1>::v<C2 *>), 102); EXPECT((A3<C3>::v<C5 *>), 305); EXPECT((A3<C5>::v<C1>), 0);
  EXPECT((A4<C1>::v<C2>), 102); EXPECT((A4<C3>::v<C5>), 305);
  EXPECT((A5<C1>::In::v<C2>), 102); EXPECT((A5<C3>::In::v<C5>), 305);
  EXPECT((A6<C1>::In<C2>::v<C3>), 10203); EXPECT((A6<C5>::In<C3>::v<C2>), 50302);
  EXPECT((A7<C1>::v<C2>), 1); EXPECT((A7<C7>::v<C2>), 702);
  EXPECT((A8<C1>::v<C2>), 0); EXPECT((A8<C1 *>::v<C2>), 102); EXPECT((A8<C5 *>::v<C3>), 503);
  EXPECT((A9<C1, C2>::v<C3>), 203); EXPECT((A9<>::v<C3>), 3); EXPECT((A9<C1, C1, C1>::v<C5>), 305);
  EXPECT((A10<C1>::v<C2>), 102); EXPECT((A10<C5>::v<C3>), 503);
  EXPECT((A11<C1>::v<C2>), 102); EXPECT((A11<C5>::v<C3>), 503);
  EXPECT((v12<C3, 5>), 305); EXPECT((v12<C5, 7>), 507);
  printf(bad ? "FAIL\n" : "ok\n");
  return bad;
}
