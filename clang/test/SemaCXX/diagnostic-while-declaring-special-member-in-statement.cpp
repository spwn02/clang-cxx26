// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// The statements that can hold a case condition (if, while, for) make what they
// diagnose known to the diagnostics of the copies of the code that a case
// condition makes (see Sema::CaseCodeDiagnostics), whether or not they have
// one. The key of a diagnostic has the instantiation stack, and the context
// that says that a special member is being declared holds the special member
// where the other contexts hold template arguments: it was asked for them, and
// asserted (and read what the member holds in a build without assertions).
//
// Overload resolution that is made to declare the implicit default constructor
// of Outer considers the constructor of Field that is a template, and checks
// its constraint, which instantiates Probe<int>, whose static assertion fails.

template <class T> struct Probe {
  static_assert(sizeof(T) != 4, "probe"); // expected-error {{static assertion failed due to requirement 'sizeof(int) != 4': probe}} \
                                          // expected-note {{expression evaluates to '4 != 4'}}
};

struct Field { // expected-note {{while checking constraint satisfaction for template 'Field<int>' required here}} expected-note {{while substituting deduced template arguments into function template 'Field' [with U = (no value)]}}
  template <class U = int> requires (sizeof(Probe<U>) > 0) Field(); // expected-note {{in instantiation of template class 'Probe<int>' requested here}} expected-note {{while substituting template arguments into constraint expression here}}
};

struct Outer { Field f; }; // expected-note {{while declaring the implicit default constructor for 'Outer'}} expected-note 2{{default constructor of 'Outer' is implicitly deleted because field 'f' has no default constructor}}

void in_if(bool b) {
  if (b) {
    Outer o; // expected-error {{call to implicitly-deleted default constructor of 'Outer'}} 
  }
}

void in_for() {
  for (int i = 0; i < 1; ++i) {
    Outer o2; // expected-error {{call to implicitly-deleted default constructor of 'Outer'}}
  }
}
