// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A static member function and an explicit object member function have no
// 'this': a contract specifier, which is parsed with the function's
// declarator, must not name a member without an object there. The predicate
// was accepted, and code generation then asked for a 'this' that did not
// exist (an assertion in LoadCXXThis, a null dereference in a release build).

struct S {
  bool ok() const { return true; }
  static bool sok() { return true; }
  int v = 1;

  // An explicit object member function.
  template <class Self>
  auto deduced(this Self &&self) -> int pre(ok()) { return self.v; } // expected-error {{call to non-static member function without an object argument}}
  int member_call(this S &self) pre(ok()) { return self.v; }         // expected-error {{call to non-static member function without an object argument}}
  int data_member(this S &self) pre(v > 0) { return self.v; }        // expected-error {{invalid use of member 'v' in explicit object member function}}
  int explicit_this(this S &self) pre(this->ok()) { return self.v; } // expected-error {{invalid use of 'this' in a function with an explicit object parameter}}
  int result_name(this S &self) post(r : ok()) { return self.v; }    // expected-error {{call to non-static member function without an object argument}}
  int in_assert(this S &self) {
    contract_assert(ok());                                           // expected-error {{call to non-static member function without an object argument}}
    return self.v;
  }

  // A static member function.
  static int static_member_call() pre(ok()) { return 1; }            // expected-error {{call to non-static member function without an object argument}}
  static int static_data() pre(v > 0) { return 1; }                  // expected-error {{invalid use of member 'v' in static member function}}
  static int static_this() pre(this != nullptr) { return 1; }        // expected-error {{invalid use of 'this' outside of a non-static member function}}
  static int static_result() post(r : r == 1 && ok()) { return 1; }  // expected-error {{call to non-static member function without an object argument}}

  // The same names are fine where an object exists, or the member is static.
  int via_object(this S &self) pre(self.ok() && self.v > 0) post(r : r == self.v) { return self.v; }
  template <class Self>
  int via_object_template(this Self &&self) pre(self.ok()) { return self.v; }
  int static_callee(this S &self) pre(sok()) { return self.v; }
  static int static_to_static() pre(sok()) { return 1; }
  int implicit_object() pre(ok() && v > 0) post(r : r == v) { return v; }
  int this_in_implicit_object() pre(this->ok()) { return v; }
  int lambda_in_contract() pre([&] { return ok(); }()) { return v; }
};

void use() {
  S s;
  (void)s.via_object();
  (void)s.via_object_template();
  (void)s.static_callee();
  (void)S::static_to_static();
  (void)s.implicit_object();
  (void)s.this_in_implicit_object();
  (void)s.lambda_in_contract();
}

// Defined outside the class.
struct T {
  bool ok() const { return true; }
  int v = 1;
  int fine(this T &self) pre(self.ok());
  int bad(this T &self);
};
int T::fine(this T &self) pre(self.ok()) { return self.v; }
int T::bad(this T &self) pre(ok()) { return self.v; } // expected-error {{call to non-static member function without an object argument}}

// A class template.
template <class X> struct W {
  bool ok() const { return true; }
  int v = 1;
  int bad(this W &self) pre(v > 0) { return self.v; }    // expected-error {{invalid use of member 'v' in explicit object member function}}
  int fine(this W &self) pre(self.ok()) { return self.v; }
};
void use_w() {
  W<int> w;
  (void)w.fine();
}

// The exception specification is parsed in the same scope but is not a contract
// specifier: it keeps the diagnostics it had before (it is not a constant
// expression), and the 'this' of a static member function there is diagnosed
// by CXX/expr/expr.prim/expr.prim.general/p3-0x.cpp.
struct N {
  bool ok() const { return true; }
  int noexcept_member(this N &self) noexcept(ok()) { return 1; } // expected-error {{noexcept specifier argument is not a constant expression}} expected-note {{implicit use of 'this' pointer is only allowed within the evaluation of a call to a 'constexpr' member function}}
  int noexcept_object(this N &self) noexcept(noexcept(self.ok())) { return 1; }
};
