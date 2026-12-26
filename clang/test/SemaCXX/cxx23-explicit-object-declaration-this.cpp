// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [expr.prim.this]: 'this' shall not appear within the declaration of an
// explicit object member function, and [expr.prim.id.general]p3 does not let
// the name of a non-static member function stand for a call on an implicit
// object, nor the name of a non-static data member be evaluated, in a function
// that has no object: the trailing return type, the requires-clause, the
// exception specification and the parameters of an explicit object member
// function are diagnosed where they are written, as a contract specifier is
// (Contracts/contract-implicit-this-no-implicit-object.cpp). The parser entered
// the scope of 'this' for the declarators of every member function, and the
// requires-clause and the return type were accepted: the name of a member
// function was a call on the implicit 'this', diagnosed, if at all, where the
// function was used, at no token (invalid use of 'this' in a function with an
// explicit object parameter). A data member in an unevaluated operand is well
// formed (SemaCXX/cxx23-explicit-object-declaration-member-name.cpp), and so
// is a static member, and a member function with an implicit object (and a
// static member function, whose declaration stays diagnosed as it was by
// CXX/expr/expr.prim/expr.prim.general/p3-0x.cpp).

template <class T, class U> inline constexpr bool same = false;
template <class T> inline constexpr bool same<T, T> = true;

//===----------------------------------------------------------------------===//
// Well-formed: an unevaluated data member, a static member, a type, a pointer
// to member, an explicit object.
//===----------------------------------------------------------------------===//

struct Valid {
  int v = 1;
  static constexpr int sv = 1;
  constexpr bool ok() const { return true; }
  static constexpr bool sok() { return true; }
  using ty = int;
  int w[2] = {1, 2};

  // The trailing return type.
  auto tr_v(this Valid &) -> decltype(v);
  auto tr_paren_v(this Valid &) -> decltype((v));
  auto tr_sv(this Valid &) -> decltype(sv);
  auto tr_sok(this Valid &) -> decltype(sok());
  auto tr_sizeof_v(this Valid &) -> decltype(sizeof(v));
  auto tr_v_plus(this Valid &) -> decltype(v + 1);
  auto tr_qualified_v(this Valid &) -> decltype(Valid::v);
  auto tr_ptm_ok(this Valid &) -> decltype(&Valid::ok);
  auto tr_ptm_v(this Valid &) -> decltype(&Valid::v);
  auto tr_type(this Valid &) -> ty;
  auto tr_index(this Valid &) -> decltype(w[0]);
  auto tr_sizeof_w(this Valid &) -> decltype(sizeof(w));
  template <class Self> auto tt_v(this Self &&) -> decltype(v);
  template <class Self> auto tt_sok(this Self &&) -> decltype(sok());
  template <class Self> auto tt_sizeof_v(this Self &&) -> decltype(sizeof(v));
  template <class Self> auto tt_self(this Self &&self) -> decltype(self.ok());

  // The parameters.
  auto pa_decltype_v(this Valid &, decltype(v) a) -> int;
  auto pa_default_sizeof_v(this Valid &, int a = sizeof(v)) -> int;
  auto pa_default_sv(this Valid &, int a = sv) -> int;
  auto pa_default_sok(this Valid &, int a = sok()) -> int;

  // The requires-clause.
  template <class Self> auto rq_sizeof_v(this Self &&) -> int requires (sizeof(v) > 0);
  template <class Self> auto rq_sok(this Self &&) -> int requires (sok());
  template <class Self> auto rq_sv(this Self &&) -> int requires (sv > 0);
  template <class Self> auto rq_qualified_sizeof_v(this Self &&) -> int requires (sizeof(Valid::v) > 0);
  template <class Self> auto rq_ptm(this Self &&) -> int requires (&Valid::ok != nullptr);
  template <class Self> auto rq_self(this Self &&self) -> int requires (sizeof(self.v) > 0 && same<Self, Valid &>);
  template <class Self> auto rq_trailing(this Self &&) -> decltype(v) requires (sizeof(v) > 0);

  // The exception specification.
  void ne_sizeof_v(this Valid &) noexcept(sizeof(v) > 0);
  void ne_sv(this Valid &) noexcept(sv > 0);
  void ne_self(this Valid &self) noexcept(noexcept(self.ok()));

  // A function with an implicit object keeps its 'this'.
  auto io_ok() -> decltype(ok());
  auto io_ok_const() const -> decltype(ok());
  auto io_this() const -> decltype(this->v);
  template <class T> auto io_rq() requires (ok());
  void io_ne() noexcept(noexcept(ok()));
  auto io_trailing_this() -> decltype(this->ok());
};

extern Valid &valid;
static_assert(same<decltype(valid.tr_v()), int>);
static_assert(same<decltype(valid.tr_paren_v()), int &>);
static_assert(same<decltype(valid.tr_sv()), int>);
static_assert(same<decltype(valid.tr_sok()), bool>);
static_assert(same<decltype(valid.tr_sizeof_v()), unsigned long>);
static_assert(same<decltype(valid.tr_v_plus()), int>);
static_assert(same<decltype(valid.tr_qualified_v()), int>);
static_assert(same<decltype(valid.tr_ptm_ok()), bool (Valid::*)() const>);
static_assert(same<decltype(valid.tr_ptm_v()), int Valid::*>);
static_assert(same<decltype(valid.tr_type()), int>);
static_assert(same<decltype(valid.tr_index()), int &>);
static_assert(same<decltype(valid.tt_v()), int>);
static_assert(same<decltype(valid.tt_sok()), bool>);
static_assert(same<decltype(valid.tt_self()), bool>);
static_assert(same<decltype(valid.pa_decltype_v(1)), int>);
static_assert(same<decltype(valid.pa_default_sizeof_v()), int>);
static_assert(same<decltype(valid.pa_default_sok()), int>);
// The requires-clauses are satisfied for the object they are called on.
static_assert(requires { valid.rq_sizeof_v(); });
static_assert(requires { valid.rq_sok(); });
static_assert(requires { valid.rq_sv(); });
static_assert(requires { valid.rq_qualified_sizeof_v(); });
static_assert(requires { valid.rq_ptm(); });
static_assert(requires { valid.rq_self(); });
static_assert(requires { valid.rq_trailing(); });
static_assert(noexcept(valid.ne_sizeof_v()));
static_assert(noexcept(valid.ne_sv()));
static_assert(same<decltype(valid.io_ok()), bool>);
static_assert(same<decltype(valid.io_this()), int>);

// With definitions, and the declarations out of line.
struct Defined {
  int v = 1;
  constexpr bool ok() const { return true; }
  template <class Self> constexpr auto a(this Self &&self) -> decltype(v) { return self.v + 1; }
  template <class Self> constexpr auto b(this Self &&self) requires (sizeof(v) == sizeof(int)) { return self.v + 2; }
  constexpr auto c(this Defined &self) -> decltype(sizeof(v)) { return self.v + 3; }
  template <class Self> auto d(this Self &&) -> decltype(v);
  template <class Self> auto e(this Self &&) requires (sizeof(v) > 0);
  auto f(this Defined &) -> decltype(v);
  void g(this Defined &) noexcept(sizeof(v) > 0);
};
template <class Self> auto Defined::d(this Self &&self) -> decltype(v) { return self.v; }
template <class Self> auto Defined::e(this Self &&self) requires (sizeof(v) > 0) { return self.v; }
auto Defined::f(this Defined &self) -> decltype(v) { return self.v; }
void Defined::g(this Defined &) noexcept(sizeof(v) > 0) {}
constexpr int run_defined() {
  Defined d;
  return d.a() * 100 + d.b() * 10 + d.c();
}
static_assert(run_defined() == 2 * 100 + 3 * 10 + 4);
void use_defined(Defined &d) { (void)d.d(); (void)d.e(); (void)d.f(); d.g(); }

// A class template: the members are checked where the template is defined, and
// again, the same way, for an instantiation.
template <class T> struct Template {
  T t;
  static constexpr int sv = 1;
  constexpr bool ok() const { return true; }
  static constexpr bool sok() { return true; }
  auto g1(this Template &) -> decltype(t);
  auto g2(this Template &) -> decltype(sizeof(t));
  auto g3(this Template &) -> decltype(sok());
  template <class Self> auto g4(this Self &&) -> decltype(t);
  template <class Self> auto g5(this Self &&self) -> decltype(self.ok());
  template <class Self> auto g6(this Self &&self) -> decltype(self.t) requires (sizeof(t) > 0);
  template <class Self> auto g7(this Self &&) -> int requires (sizeof(t) > 0 && sok());
  template <class Self> auto g8(this Self &&self) noexcept(noexcept(self.ok())) -> bool { return self.ok(); }
  auto g9(this Template &) -> int requires (sizeof(T) > 0 && sv > 0);
  void g10(this Template &) noexcept(sizeof(t) > 0);
  auto i1() -> decltype(ok());
  auto i2() const -> decltype(this->t);
  template <class U> auto i3() requires (ok());
};
extern Template<char> &tc;
static_assert(same<decltype(tc.g1()), char>);
static_assert(same<decltype(tc.g2()), unsigned long>);
static_assert(same<decltype(tc.g3()), bool>);
static_assert(same<decltype(tc.g4()), char>);
static_assert(same<decltype(tc.g5()), bool>);
static_assert(same<decltype(tc.g6()), char>);
static_assert(requires { tc.g7(); });
static_assert(requires { tc.g9(); });
static_assert(!noexcept(tc.g8()));
static_assert(same<decltype(tc.i1()), bool>);

// A dependent base: the name that the using-declaration brings in is found when
// the function is declared by the instantiation, which has no object either.
template <class T> struct Base {
  int bv = 1;
  bool bok() const { return true; }
  static bool bsok() { return true; }
};
template <class T> struct Derived : Base<T> {
  using Base<T>::bv;
  using Base<T>::bsok;
  auto d1(this Derived &) -> decltype(bv);
  auto d2(this Derived &) -> decltype(bsok());
  template <class Self> auto d3(this Self &&) -> decltype(sizeof(bv));
};
extern Derived<int> &dd;
static_assert(same<decltype(dd.d1()), int>);
static_assert(same<decltype(dd.d2()), bool>);

//===----------------------------------------------------------------------===//
// Ill-formed: a call of a member function without an object, 'this'.
//===----------------------------------------------------------------------===//

struct Invalid {
  int v = 1;
  static constexpr int sv = 1;
  constexpr bool ok() const { return true; }
  static constexpr bool sok() { return true; }
  int w[2] = {1, 2};

  // The trailing return type.
  auto tr_ok(this Invalid &) -> decltype(ok()); // expected-error {{call to non-static member function without an object argument}}
  auto tr_qualified_ok(this Invalid &) -> decltype(Invalid::ok()); // expected-error {{call to non-static member function without an object argument}}
  auto tr_sizeof_ok(this Invalid &) -> decltype(sizeof(ok())); // expected-error {{call to non-static member function without an object argument}}
  auto tr_noexcept_ok(this Invalid &) -> decltype(noexcept(ok())); // expected-error {{call to non-static member function without an object argument}}
  auto tr_ok_plus(this Invalid &) -> decltype(ok() + 1); // expected-error {{call to non-static member function without an object argument}}
  auto tr_v_plus_ok(this Invalid &) -> decltype(v + ok()); // expected-error {{call to non-static member function without an object argument}}
  auto tr_bare_ok(this Invalid &) -> decltype(ok); // expected-error {{call to non-static member function without an object argument}}
  auto tr_this(this Invalid &) -> decltype(this); // expected-error {{invalid use of 'this' in a function with an explicit object parameter}}
  auto tr_this_v(this Invalid &) -> decltype(this->v); // expected-error {{invalid use of 'this' in a function with an explicit object parameter}}
  template <class Self> auto tt_ok(this Self &&) -> decltype(ok()); // expected-error {{call to non-static member function without an object argument}}
  template <class Self> auto tt_this_v(this Self &&) -> decltype(this->v); // expected-error {{invalid use of 'this' in a function with an explicit object parameter}}
  template <class Self> auto tt_dependent_ok(this Self &&) -> decltype(ok() + sizeof(Self)); // expected-error {{call to non-static member function without an object argument}}

  // The parameters.
  auto pa_decltype_ok(this Invalid &, decltype(ok()) a) -> int; // expected-error {{call to non-static member function without an object argument}}
  auto pa_default_v(this Invalid &, int a = v) -> int; // expected-error {{invalid use of non-static data member 'v'}}
  auto pa_default_ok(this Invalid &, int a = ok()) -> int; // expected-error {{call to non-static member function without an object argument}}

  // The requires-clause.
  template <class Self> auto rq_ok(this Self &&) requires (ok()); // expected-error {{call to non-static member function without an object argument}}
  template <class Self> auto rq_sizeof_ok(this Self &&) requires (sizeof(ok()) > 0); // expected-error {{call to non-static member function without an object argument}}
  template <class Self> auto rq_noexcept_ok(this Self &&) requires (noexcept(ok())); // expected-error {{call to non-static member function without an object argument}}
  template <class Self> auto rq_this(this Self &&) requires (this->v > 0); // expected-error {{invalid use of 'this' in a function with an explicit object parameter}}
  template <class Self> auto rq_trailing_ok(this Self &&) -> int requires (ok()); // expected-error {{call to non-static member function without an object argument}}

  // The exception specification.
  void ne_ok(this Invalid &) noexcept(noexcept(ok())); // expected-error {{call to non-static member function without an object argument}}
  void ne_ok_direct(this Invalid &) noexcept(ok()); // expected-error {{call to non-static member function without an object argument}}
  void ne_v(this Invalid &) noexcept(v > 0); // expected-error {{invalid use of member 'v' in explicit object member function}}
};

// Defined out of line: a declaration that is well-formed in the class cannot be
// matched with a definition that is not; both are diagnosed.
struct OutOfLine {
  bool ok() const { return true; }
  int v = 1;
  template <class Self> auto a(this Self &&) -> decltype(v);
  template <class Self> auto b(this Self &&) -> decltype(ok()); // expected-error {{call to non-static member function without an object argument}}
  template <class Self> auto c(this Self &&) requires (ok()); // expected-error {{call to non-static member function without an object argument}}
  auto d(this OutOfLine &) -> decltype(ok()); // expected-error {{call to non-static member function without an object argument}}
  void e(this OutOfLine &) noexcept(noexcept(ok())); // expected-error {{call to non-static member function without an object argument}}
};
template <class Self> auto OutOfLine::a(this Self &&) -> decltype(v) { return 1; }
template <class Self> auto OutOfLine::b(this Self &&) -> decltype(ok()) { return 1; } // expected-error {{call to non-static member function without an object argument}}
template <class Self> auto OutOfLine::c(this Self &&) requires (ok()) { return 1; } // expected-error {{call to non-static member function without an object argument}}
auto OutOfLine::d(this OutOfLine &) -> decltype(ok()) { return 1; } // expected-error {{call to non-static member function without an object argument}}
void OutOfLine::e(this OutOfLine &) noexcept(noexcept(ok())) {} // expected-error {{call to non-static member function without an object argument}}

// A class template.
template <class T> struct InvalidTemplate {
  T t;
  bool ok() const { return true; }
  auto g1(this InvalidTemplate &) -> decltype(ok()); // expected-error {{call to non-static member function without an object argument}}
  auto g2(this InvalidTemplate &) -> decltype(this->t); // expected-error {{invalid use of 'this' in a function with an explicit object parameter}}
  auto g3(this InvalidTemplate &) -> int requires (ok()); // expected-error {{call to non-static member function without an object argument}}
  template <class Self> auto g4(this Self &&) -> decltype(ok()); // expected-error {{call to non-static member function without an object argument}}
  void g5(this InvalidTemplate &) noexcept(noexcept(ok())); // expected-error {{call to non-static member function without an object argument}}
  auto g6(this InvalidTemplate &) -> decltype(ok() + T{}); // expected-error {{call to non-static member function without an object argument}}
};

// The function that has an object, and the static function, are as they were.
struct Controls {
  int v = 1;
  bool ok() const { return true; }
  static bool sok() { return true; }
  auto s1() -> decltype(ok());
  static auto s2() -> decltype(ok()); // expected-error {{'this' cannot be implicitly used in a static member function declaration}}
  static auto s3() -> decltype(this->v); // expected-error {{'this' cannot be used in a static member function declaration}}
  template <class T> static auto s4() requires (ok()); // expected-error {{'this' cannot be implicitly used in a static member function declaration}}
  static void s5() noexcept(noexcept(ok())); // expected-error {{'this' cannot be implicitly used in a static member function declaration}}
};
