// RUN: %clang_cc1 -std=c++17 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// [dcl.init.ref]p5.4: otherwise, T1 shall not be reference-related to T2. 'const int *' and
// 'int *' are reference-related but not reference-compatible, so no temporary is created
// (CWG2801).

void f() {
  int *p = nullptr;
  const int *&&r = static_cast<int *&&>(p); // expected-error {{binding reference of type 'const int *' to value of type 'int *' not permitted due to incompatible qualifiers}}
  int *const &ok = p;
  const int *const &ok2 = p; // direct binding after a qualification conversion
  const int *q = p;
  const int *const &ok3 = q;
}

void g(const int *&&); // expected-note {{candidate function not viable: no known conversion from 'int *' to 'const int *&&' for 1st argument}}
void h() {
  int *p = nullptr;
  g(static_cast<int *&&>(p)); // expected-error {{no matching function}}
}

// The result of a conversion function is the initializer of the reference
// ([dcl.init.ref]p5.4: it direct-initializes the reference): a result that is
// reference-related but not reference-compatible to the referenced type cannot
// bind through a temporary either. Overload resolution has to agree with the
// initialization, or it keeps a candidate that the initialization then rejects.
namespace conversion_function_result {
struct V {};
struct H { operator V *() const; /* #H_conv */ };

int f(const V *const &);
long f(const V *&&);
void call(const H &h, H &&r) {
  static_assert(__is_same(decltype(f(h)), int), "");
  static_assert(__is_same(decltype(f(static_cast<H &&>(r))), int), "");
  static_assert(__is_same(decltype(f(H())), int), "");
}

// Without the lvalue reference candidate, the call has no viable function.
long only(const V *&&); // expected-note 2 {{candidate function not viable: no known conversion from}}
void call_only(const H &h) {
  only(h); // expected-error {{no matching function for call to 'only'}}
  only(H()); // expected-error {{no matching function for call to 'only'}}
}

// A template conversion function, a class member, and a container's key.
struct T { template <class U> operator U *() const; };
int g(const V *const &);
long g(const V *&&);
void call_template(const T &t) {
  // deduces U = const V for the reference parameter's referent: the result is const V *, compatible
  static_assert(__is_same(decltype(g(t)), long), "");
}

// Results that are reference-compatible still bind directly and are chosen
// over the lvalue reference.
struct C { operator const V *() const; };
void call_compatible(const C &c) {
  static_assert(__is_same(decltype(f(c)), long), "");
}

// A conversion function to a class derived from the referenced type.
struct Base {};
struct Derived : Base {};
struct HD { operator Derived() const; };
int b(const Base &);
long b(Base &&);
void call_derived(const HD &h) {
  static_assert(__is_same(decltype(b(h)), long), "");
}

// A conversion to an unrelated type goes through a temporary as before.
struct HI { operator int() const; };
int l(const long &);
long l(long &&);
void call_unrelated(const HI &h) {
  static_assert(__is_same(decltype(l(h)), long), "");
}

// Multi-level qualification. char ** converts to const char *const *const, so
// that result is compatible with the referenced type and binds as before;
// char ** does not convert to const char *const * (the qualification is added at
// the second level only), so the rvalue reference candidate is not viable.
struct HP { operator char **() const; };
int p(const char *const *const &);
long p(const char *const *const &&);
int q(const char *const *const &);
long q(const char *const *&&);
void call_pp(const HP &h) {
  static_assert(__is_same(decltype(p(h)), long), "");
  static_assert(__is_same(decltype(q(h)), int), "");
}

// A prvalue of a type that is not a class has no cv-qualification, so the
// result of a conversion function with a cv-qualified result is not related to
// the referenced type through its qualification: the reference binds to it.
struct CI { operator const int(); };
struct VI { operator volatile int(); }; // expected-warning 0+ {{volatile-qualified return type}}
struct PI { operator int *const(); };
void take_int(int &&);
void take_ptr(int *&&);
int pick(const int &);
long pick(int &&);
void call_cv_prvalue(CI c, VI v, PI p) {
  take_int(c);
  take_int(v);
  take_ptr(p);
  static_assert(__is_same(decltype(pick(c)), long), "");
  int &&r = CI();
  (void)r;
}

// The initialization agrees.
void init(const H &h) {
  const V *const &ok = h;
  const V *&&bad = h; // expected-error {{no viable conversion from 'const H' to 'const V *'}}
  // expected-note@#H_conv {{candidate function}}
}
} // namespace conversion_function_result
