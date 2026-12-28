// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note %s

// The constraint of the call operator of a generic lambda-expression in a
// postcondition names the init-capture of the lambda ('[k = r](auto z) requires
// (sizeof(k) == sizeof(z))') when the function's return type is deduced: the
// lambda-expression is built again when the type of the result is known, and
// the constraint named the init-capture of the one that was parsed ("declaration
// not instantiated in this scope"). It is checked for the init-capture of the
// one that it is the constraint of: satisfied for the result of one
// specialization and not for another.

template <class T> auto in_template(const T q)
    post(r : [k = r](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; }(q - 1)) { return q; }

auto not_a_template(const int q)
    post(r : [k = r](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; }(q - 1)) { return q; }

// The constraint names the init-capture and a parameter of the function.
template <class T> auto with_parameter(const T q)
    post(r : [k = r](auto z) requires (sizeof(k) == sizeof(z) && sizeof(q) == sizeof(T)) { return k > z; }(q - 1)) { return q; }

// The result type is not deduced: the lambda-expression is not built again.
template <class T> T known(const T q)
    post(r : [k = r](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; }(q - 1)) { return q; }

int use() {
  return in_template(2) + not_a_template(2) + with_parameter(2) + int(with_parameter(2L)) + known(2);
}

// Satisfied for one result and not for another.
template <class T> auto picks(const T q)
    post(r : [k = r](auto z) requires (sizeof(k) == sizeof(int)) { return true; }(0)) { return q; } // expected-error {{no matching function for call to object of type}}
int picks_int = picks(1);
int picks_other_int = picks(2);
long picks_long = picks(1L); // expected-note {{in instantiation of function template specialization 'picks<long>' requested here}}

// The constraint is not satisfied for the function that is not a template.
auto not_satisfied(const int q)
    post(r : [k = r](auto z) requires (sizeof(k) != sizeof(int)) { return true; }(0)) { return q; } // expected-error {{no matching function for call to object of type}}
