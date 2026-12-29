// RUN: %clang_cc1 -std=c++29 -fsyntax-only -fcxx-exceptions -verify %s

// The temporaries of a handler end with it: a result that is a reference to one
// of them dangles, as that of a return statement does ([stmt.return]p6).

struct S { int v; S(int i) : v(i) {} ~S() {} };
const S &make();

template <class T> int instantiated(T x) {
  const T &r = match (x) -> const T & { case _ => T(2); }; // expected-error {{returning reference to local temporary object}}
  return 0;
}

void f(int x, S s) {
  (void)(match (x) -> const S & { case _ => S(1); }); // expected-error {{returning reference to local temporary object}}
  (void)(match (x) -> const int & { case _ => S(1).v; }); // expected-error {{returning reference to local temporary object}}
  (void)(match (x) -> const long & { case _ => x; }); // expected-error {{returning reference to local temporary object}}
  (void)(match (x) -> S && { case _ => S(2); }); // expected-error {{returning reference to local temporary object}}
  (void)(match (x) -> const S & { case 0 => s; case _ => S(1); }); // expected-error {{returning reference to local temporary object}}
  // One error, where it is returned from the do-expression.
  (void)(match (x) -> const S & { case _ => do -> const S & { do_return S(1); }; }); // expected-error {{returning reference to local temporary object}}
  instantiated(s); // expected-note {{in instantiation of function template specialization}}

  // Objects that outlive the handler.
  const S &r1 = match (x) -> const S & { case 0 => s; case _ => make(); };
  int r2 = (match (S(3)) -> const S & { case const auto &y => y; }).v;
  int r3 = match (x) -> const int & { case const int &y => y; };
  const S &r4 = match (x) -> const S & { case _ => match (x) -> const S & { case _ => s; }; };
  const S &r5 = match (x) -> const S & { case _ => throw 1; };
  const S &r6 = match (x) { case _ => S(1); };
}
