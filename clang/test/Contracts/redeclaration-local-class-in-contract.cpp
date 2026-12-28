// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -DCXX29 -fsyntax-only -verify %s

// [dcl.contract.func]p7: the contract of a redeclaration is compared with the
// one of the first declaration. The local classes and enumerations that the
// lambdas and the do-expressions of the two predicates declare correspond to
// each other, with all their members, and the function that is defined without
// the contract gets the one of the first declaration, made again for its own
// parameters.

int f1(const int q) pre([](int k) { struct L { int v; int g() const { return v; } }; return L{k}.g() > 0; }(q));
int f1(const int q) { return q; }

int f2(const int q) pre([](int k) { enum class E { A }; E e = E::A; return e == E::A && k > 0; }(q));
int f2(const int q) { return q; }

int f3(const int q) pre([] { typedef struct { int v; } A; return A{1}.v > 0; }());
int f3(const int q) { return q; }

int f4(const int q) pre([](int k) { struct L { L(int a) : v(a) {} int v; }; L l(3); return l.v < k; }(q));
int f4(const int q) { return q; }

// The same tokens again.
int f5(const int q) pre([](int k) { struct L { int v; int g() const { return v; } }; return L{k}.g() > 0; }(q));
int f5(const int q) pre([](int k) { struct L { int v; int g() const { return v; } }; return L{k}.g() > 0; }(q)) { return q; }

// Other tokens.
int f6(const int q) pre([](int k) { struct L { int v; int g() const { return v; } }; return L{k}.g() > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int f6(const int q) pre([](int k) { struct L { int v; int g() const { return v + 1; } }; return L{k}.g() > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}

// A handler that names the exception of a contract that is made again.
struct Er { int v; };
template <class T> int f7(const T q) pre([] { return [](const Er &e) { return [&] { return e.v > 0; }(); }(Er{3}); }());
template <class T> int f7(const T q) { return q; }
int use7 = f7(3);

#ifdef CXX29
template <class T> int g1(const T q) pre(do { struct L { union { int x; char c; }; }; L l{{1}}; do_return l.x > 0; });
template <class T> int g1(const T q) { return q; }
int c1 = g1(3);

template <class T> int g2(const T q) pre(do { enum { K = 3 }; int a[K] = {}; do_return a[0] == 0; });
template <class T> int g2(const T q) pre(do { enum { K = 3 }; int a[K] = {}; do_return a[0] == 0; }) { return q; }
int c2 = g2(3);

template <class T> int g3(const T q) pre(do { struct L { T v; bool operator==(const L &) const = default; }; do_return L{q} == L{q}; });
template <class T> int g3(const T q) { return q; }
int c3 = g3(3) + g3(4L);
#endif
