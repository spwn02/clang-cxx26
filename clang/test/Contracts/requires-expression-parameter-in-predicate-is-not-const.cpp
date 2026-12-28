// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note -DCXX29 %s

// An id-expression in the predicate of a contract assertion names the entities
// that are declared outside the assertion as const objects, the function
// parameters among them ([basic.contract.general]). That is the id-expression
// that is written in the predicate: a concept that is named by the predicate
// is the one whose requires-expression is substituted into it, and the
// requires-expression has parameters of its own that the expression modifies
// ('++i'), and that is not an expression of the predicate. The parameter of
// the requires-expression was a const object then, the constraint was not
// satisfied, and the function could not be declared with the contract.

template <class I> concept Inc = requires(I i) { ++i; };
template <class I> concept Deref = requires(I i) { *i++; };
template <class I> concept Cmp = requires(I a, I b) { a = b; --a; };

template <Inc I> bool use(I) { return true; }
template <Deref I> bool deref(I) { return true; }
template <Cmp I> bool cmp(I, I) { return true; }

struct It {
  int *p;
  It &operator++() { ++p; return *this; }
  It operator++(int) { It t = *this; ++p; return t; }
  It &operator--() { --p; return *this; }
  int &operator*() const { return *p; }
};

static_assert(Inc<It>);
static_assert(Deref<It>);
static_assert(Cmp<It>);

int f(It p) pre(use(p));
int g(const It p) pre(use(p)) post(r : deref(p));
int h(It p, It q) pre(cmp(p, q)) { return 0; }
template <class T> int t(T p) pre(use(p)) { return 0; }
struct S {
  int m(It p) pre(use(p) && deref(p));
};
int f(It p) { return 0; }
int g(const It p) { return 0; }
int S::m(It) { return 0; }

int use_t() { return t(It{}); }

// The parameters of the function, and of a requires-expression that the
// predicate writes, are not changed by that.
int c1(const int q) pre(requires(int z) { ++z; });
int c2(const int q) pre(requires(int q) { ++q; });
int c3(const int q) pre(requires { ++q; }); // expected-error {{cannot assign to variable 'q' with const-qualified type 'const int'}}
int c4(const int q) pre([&] { ++q; return true; }()); // expected-error {{cannot assign to variable 'q' with const-qualified type 'const int'}}

// What is written in a macro that is defined before the predicate is in the
// predicate where the macro is expanded: the parameter is const there too.
#define INCREMENT ++q
#define BUMP(x) (++x > 0)
#define LAMBDA [&] { ++q; return true; }()
#define CONTRACT pre(++q > 0)
int m1(const int q) pre(INCREMENT > 0); // expected-error {{cannot assign to variable 'q' with const-qualified type 'const int'}}
int m2(const int q) pre(BUMP(q)); // expected-error {{cannot assign to variable 'q' with const-qualified type 'const int'}}
int m3(const int q) pre(LAMBDA); // expected-error {{cannot assign to variable 'q' with const-qualified type 'const int'}}
int m4(const int q) post(r : (++q, r > 0)); // expected-error {{cannot assign to variable 'q' with const-qualified type 'const int'}}
int m5(const int q) CONTRACT; // expected-error {{cannot assign to variable 'q' with const-qualified type 'const int'}}
