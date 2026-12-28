// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note %s

// A member function of a class that a do-expression of a contract specifier
// declares cannot odr-use a parameter of the function or the result name: they
// are local entities of the function that the specifier belongs to, and the
// class is a local class of it ([expr.prim.id.unqual]). The parameters are
// declared in the declaration of the function before the function is, and what
// is done for a parameter that the next one names ('int f(int a, int b = a)')
// is not what is to be done here.

int parameter(const int q) pre(do { struct L { int get() const { return q; } }; do_return L{}.get() > 0; }) { return q; } // expected-error {{reference to local variable 'q' declared in enclosing context}}
int result(const int q) post(r : do { struct L { int get() const { return r; } }; do_return L{}.get() > 0; }) { return q; } // expected-error {{reference to local variable 'r' declared in enclosing context}}

// (In a function template the use is diagnosed where the template is
// instantiated, as in the body of a function that is a template: the do-expression
// of the specifier is in the template, whether it declares what depends on its
// parameters or not.)
template <class T> int in_template(const T q) pre(do { struct L { int get() const { return q; } }; do_return L{}.get() > 0; }) { return q; } // expected-error {{reference to local variable 'q' declared in enclosing function 'in_template<int>'}}
template <class T> int in_template_result(const T q) post(r : do { struct L { int get() const { return r; } }; do_return L{}.get() > 0; }) { return q; } // expected-error {{reference to local variable 'r' declared in enclosing function 'in_template_result<int>'}}
int instantiate() { return in_template(1) + in_template_result(1); }

struct S {
  int in_class(const int q) pre(do { struct L { int get() const { return q; } }; do_return L{}.get() > 0; }) { return q; } // expected-error {{reference to local variable 'q' declared in enclosing function 'S::in_class'}}
  int out_of_line(const int q) pre(do { struct L { int get() const { return 1; } }; do_return L{}.get() > 0; });
  int out_of_line_uses(const int q) pre(do { struct L { int get() const { return q; } }; do_return L{}.get() > 0; }); // expected-error {{reference to local variable 'q' declared in enclosing function 'S::out_of_line_uses'}}
};
int S::out_of_line(const int q) pre(do { struct L { int get() const { return q; } }; do_return L{}.get() > 0; }) { return q; } // expected-error {{reference to local variable 'q' declared in enclosing context}} expected-error {{method out-of-line definition differs in contract specifier sequence}}
int S::out_of_line_uses(const int q) pre(do { struct L { int get() const { return q; } }; do_return L{}.get() > 0; }) { return q; } // expected-error {{reference to local variable 'q' declared in enclosing context}}

// A use that is not an odr-use is fine: the operand is not evaluated.
int sizeof_parameter(const int q) pre(do { struct L { int get() const { return sizeof(q); } }; do_return L{}.get() > 0; }) { return q; }
int decltype_parameter(const int q) pre(do { struct L { decltype(q) m = 0; int get() const { return m; } }; do_return L{}.get() >= 0; }) { return q; }
int noexcept_parameter(const int q) pre(do { struct L { bool get() const noexcept(noexcept(q)) { return true; } }; do_return L{}.get(); }) { return q; }
int sizeof_result(const int q) post(r : do { struct L { int get() const { return sizeof(r); } }; do_return L{}.get() > 0; }) { return q; }
int decltype_result(const int q) post(r : do { struct L { decltype(r) m = 0; int get() const { return m; } }; do_return L{}.get() >= 0; }) { return q; }

// So is the use of a constant of the do-expression that reads its value.
int constant(const int q) pre(do { constexpr int k = 3; struct L { int get() const { return k; } }; do_return L{}.get() > 0; }) { return q; }

// A class that does not use the parameter, and one that is passed it.
int unused(const int q) pre(do { struct L { int get() const { return 1; } }; do_return L{}.get() > q; }) { return q; }
int passed(const int q) pre(do { struct L { int m; int get() const { return m; } }; do_return L{q}.get() > 0; }) { return q; }

// A function that has no contract specifier is as it was.
int ordinary(const int q) { struct L { int get() const { return q; } }; return L{}.get(); } // expected-error {{reference to local variable 'q' declared in enclosing function 'ordinary'}}
