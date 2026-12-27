// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o %t.1.ll %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o %t.2.ll %s -DREVERSED
// RUN: grep -o '@_Z[A-Za-z0-9_]*\(match_select\|do_expr\)[A-Za-z0-9_]*' %t.1.ll | sort -u > %t.1.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*\(match_select\|do_expr\)[A-Za-z0-9_]*' %t.2.ll | sort -u > %t.2.names
// RUN: FileCheck %s --input-file=%t.1.names
// RUN: diff %t.1.names %t.2.names

// The name of a function template whose signature holds a match is made from
// the hash of the match, and two declarations that are the same declaration
// have one canonical return type, which holds the match of whichever of them
// was declared first: the hash must be made of what the declarations are
// equivalent by ([temp.over.link]), so that it does not depend on that. The
// names of the two sets of names (declared in the opposite order) are the same,
// and what makes two declarations different makes their hashes different:
//   - the name of a parameter, the name of a template parameter and the way
//     that a type is spelled do not (the first of each pair has the hash of the
//     second);
//   - the position of a parameter or of a template parameter, the type, and the
//     name of a variable that the match declares do (the hashes differ).
// The functions have names of the same length, so that the sorted names are
// those of the pairs, one after the other.

using Int = int;
template <class T> struct Box { static constexpr int v = 1; };

// Parameter names ('T t' and 'T u'): one hash.
#define A1 template <class T> auto a_e1(T t) -> decltype(match (t) { case int x => x; case _ => 0; });
#define A2 template <class T> auto a_e2(T u) -> decltype(match (u) { case int x => x; case _ => 0; });
// Which parameter the match names: two hashes.
#define B1 template <class T> auto b_n1(T a, T b) -> decltype(match (a) { case int x => x; case _ => 0; });
#define B2 template <class T> auto b_n2(T a, T b) -> decltype(match (b) { case int x => x; case _ => 0; });
// The name of the variable of a pattern: two hashes.
#define C1 template <class T> auto c_n1(T t) -> decltype(match (t) { case int q => q; case _ => 0; });
#define C2 template <class T> auto c_n2(T t) -> decltype(match (t) { case int a => a; case _ => 0; });
// Names of the template parameters: one hash.
#define D1 template <class T, int N> auto d_e1(T t) -> decltype(match (t) { case _ => sizeof(T) + N; });
#define D2 template <class U, int M> auto d_e2(U t) -> decltype(match (t) { case _ => sizeof(U) + M; });
// Which template parameter the match names: two hashes.
#define E1 template <class T, class U> auto e_n1(T t) -> decltype(match (t) { case _ => sizeof(T); });
#define E2 template <class T, class U> auto e_n2(T t) -> decltype(match (t) { case _ => sizeof(U); });
// A type that is spelled with an alias: one hash.
#define F1 template <class T> auto f_e1(T t) -> decltype(match (t) { case _ => (Int)1; });
#define F2 template <class T> auto f_e2(T t) -> decltype(match (t) { case _ => (int)1; });
// Another type: two hashes.
#define G1 template <class T> auto g_n1(T t) -> decltype(match (t) { case _ => (int)1; });
#define G2 template <class T> auto g_n2(T t) -> decltype(match (t) { case _ => (long)1; });
// A member of a class that is named by a template parameter ('Box<T>::v').
#define H1 template <class T> auto h_e1(T t) -> decltype(match (t) { case int z => Box<T>::v + z; case _ => 0; });
#define H2 template <class X> auto h_e2(X t) -> decltype(match (t) { case int z => Box<X>::v + z; case _ => 0; });
// A do expression: the name of a parameter, one hash; the name of a variable
// that the body declares, two hashes.
#define I1 template <class T> auto i_e1(T t) -> decltype(do { int k = 1; do_return k + t; });
#define I2 template <class T> auto i_e2(T u) -> decltype(do { int k = 1; do_return k + u; });
#define J1 template <class T> auto j_n1(T t) -> decltype(do { int k = 1; do_return k + t; });
#define J2 template <class T> auto j_n2(T t) -> decltype(do { int m = 1; do_return m + t; });

#ifdef REVERSED
J2 J1 I2 I1 H2 H1 G2 G1 F2 F1 E2 E1 D2 D1 C2 C1 B2 B1 A2 A1
#else
A1 A2 B1 B2 C1 C2 D1 D2 E1 E2 F1 F2 G1 G2 H1 H2 I1 I2 J1 J2
#endif

void use() {
  a_e1(1); a_e2(1);
  b_n1(1, 2); b_n2(1, 2);
  c_n1(1); c_n2(1);
  d_e1<int, 1>(1); d_e2<int, 1>(1);
  e_n1<int, char>(1); e_n2<int, char>(1);
  f_e1(1); f_e2(1);
  g_n1(1); g_n2(1);
  h_e1(1); h_e2(1);
  i_e1(1); i_e2(1);
  j_n1(1); j_n2(1);
}

// CHECK: @_Z4a_e1IiEDTu14__match_selectLj[[A:[0-9]+]]EEET_
// CHECK-NEXT: @_Z4a_e2IiEDTu14__match_selectLj[[A]]EEET_
// CHECK: @_Z4b_n1IiEDTu14__match_selectLj[[B:[0-9]+]]EE
// CHECK: @_Z4b_n2IiEDTu14__match_selectLj
// CHECK-NOT: [[B]]EE
// CHECK: @_Z4c_n1IiEDTu14__match_selectLj[[C:[0-9]+]]EE
// CHECK: @_Z4c_n2IiEDTu14__match_selectLj
// CHECK-NOT: [[C]]EE
// CHECK: @_Z4d_e1IiLi1EEDTu14__match_selectLj[[D:[0-9]+]]EEET_
// CHECK-NEXT: @_Z4d_e2IiLi1EEDTu14__match_selectLj[[D]]EEET_
// CHECK: @_Z4e_n1IicEDTu14__match_selectLj[[E:[0-9]+]]EE
// CHECK: @_Z4e_n2IicEDTu14__match_selectLj
// CHECK-NOT: [[E]]EE
// CHECK: @_Z4f_e1IiEDTu14__match_selectLj[[F:[0-9]+]]EEET_
// CHECK-NEXT: @_Z4f_e2IiEDTu14__match_selectLj[[F]]EEET_
// CHECK: @_Z4g_n1IiEDTu14__match_selectLj[[G:[0-9]+]]EE
// CHECK: @_Z4g_n2IiEDTu14__match_selectLj
// CHECK-NOT: [[G]]EE
// CHECK: @_Z4h_e1IiEDTu14__match_selectLj[[H:[0-9]+]]EEET_
// CHECK-NEXT: @_Z4h_e2IiEDTu14__match_selectLj[[H]]EEET_
// CHECK: @_Z4i_e1IiEDTu9__do_exprLj[[I:[0-9]+]]EEET_
// CHECK-NEXT: @_Z4i_e2IiEDTu9__do_exprLj[[I]]EEET_
// CHECK: @_Z4j_n1IiEDTu9__do_exprLj[[J:[0-9]+]]EE
// CHECK: @_Z4j_n2IiEDTu9__do_exprLj
// CHECK-NOT: [[J]]EE
