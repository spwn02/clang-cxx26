// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A function-contract-specifier-seq that did not parse has no contract left,
// and is invalid (it was diagnosed once, where it is written). The declarations
// that are made again from it are as invalid as it is, and say nothing more:
// the lambda of a template, when the template is instantiated; a function
// whose definition redeclares it without contracts; the function template and
// its explicit specializations. Each of them made a specifier with no contract
// that was not invalid, and asserted (ContractSpecifierDecl::Create).

// A lambda in a function template, with the specifier not parsed, whatever the
// lambda is and wherever the template is used.
template <class T> int generic(T a) {
  auto l = [](auto x) pre x > 1 { return x; }; // expected-error {{expected '(' after 'pre'}}
  return l(a);
}
int use_generic() { return generic(1); }

template <class T> int generic_result(T a) {
  auto l = [](auto x) post r: r > 1 { return x; }; // expected-error {{expected '(' after 'post'}}
  return l(a);
}
int use_generic_result() { return generic_result(1); }

template <class T> int plain(T a) {
  auto l = [](int x) pre x > 1 { return x; }; // expected-error {{expected '(' after 'pre'}}
  return l(a);
}
int use_plain() { return plain(1); }

template <class T> struct Member {
  int member(T a) {
    auto l = [](auto x) pre x > 1 { return x; }; // expected-error {{expected '(' after 'pre'}}
    return l(a);
  }
};
int use_member = Member<int>().member(1);

template <class T> int variable = [](auto x) pre x > 1 { return x; }(T(1)); // expected-error {{expected '(' after 'pre'}}
int use_variable = variable<int>;

template <class T> constexpr int in_constant(T a) {
  auto l = [](auto x) pre x > 1 { return x; }; // expected-error {{expected '(' after 'pre'}}
  return l(a);
}
constexpr int use_in_constant = in_constant(1);

template <class T> int captures(T a) {
  int n = 2;
  auto l = [n](auto x) pre x > n { return x; }; // expected-error {{expected '(' after 'pre'}}
  return l(a);
}
int use_captures() { return captures(1); }

// In the declaration of a function template.
template <class T> auto probe(T a) -> decltype([](auto x) pre x > 1 { return x; }(a)); // expected-error {{expected '(' after 'pre'}}
int use_probe() { return probe(1); }

// A valid contract first, and a valid contract last.
template <class T> int valid_first(T a) {
  auto l = [](auto x) pre(x > 1) pre y > 1 { return x; }; // expected-error {{expected '(' after 'pre'}}
  return l(a);
}
int use_valid_first() { return valid_first(2); }

// A contract that did not parse, with others that did, and a result name with
// no predicate: the specifier is invalid, and what is made again from it too.
template <class T> int partial_pre(T a) {
  auto l = [](auto x) pre(x >) { return x; }; // expected-error {{expected expression}}
  return l(a);
}
int use_partial_pre() { return partial_pre(1); }

template <class T> int partial_result(T a) {
  auto l = [](auto x) post(r:) { return x; }; // expected-error {{expected expression}}
  return l(a) + l(2.0);
}
int use_partial_result() { return partial_result(1); }

// Lambdas in lambdas, and in a member function template of a class template.
template <class T> int nested(T a) {
  return [](auto x) pre x > 1 { // expected-error {{expected '(' after 'pre'}}
    return [](auto y) post r: r > 0 { return y; }(x); // expected-error {{expected '(' after 'post'}}
  }(a);
}
int use_nested() { return nested(1); }

template <class T> struct Box {
  template <class U> auto m(U a) { return [](auto x) pre x > 1 { return x; }(a); } // expected-error {{expected '(' after 'pre'}}
};
int use_box() { return Box<int>().m(1); }

// A function that is declared with the specifier not parsed and defined
// without contracts.
int redeclared(int a) pre a > 1; // expected-error {{expected '(' after 'pre'}}
int redeclared(int a) { return a; }

int redeclared_result(int a) post r: r > 1; // expected-error {{expected '(' after 'post'}}
int redeclared_result(int a) { return a; }

int redeclared_partial(int a) pre(a >); // expected-error {{expected expression}}
int redeclared_partial(int a) { return a; }

int redeclared_partial_result(int a) post(r:); // expected-error {{expected expression}}
int redeclared_partial_result(int a) { return a; }

namespace N {
constexpr int f(int x) pre x > 1; // expected-error {{expected '(' after 'pre'}}
constexpr int f(int x) { return x; }
}

// Function templates, with the specifier not parsed.
template <class T> int tmpl(T a) pre a > 1; // expected-error {{expected '(' after 'pre'}}
template <class T> int tmpl(T a) { return a; }
int use_tmpl() { return tmpl(1); }

template <class T> auto deduced(T a) post r: r > 1 { return a; } // expected-error {{expected '(' after 'post'}}
int use_deduced() { return deduced(1); }

template <class T> int specialized(T a) pre a > 1 { return a; } // expected-error {{expected '(' after 'pre'}}
template <> int specialized<long>(long a) { return a; }
template <> int specialized<char>(char a) pre b > 1 { return a; } // expected-error {{expected '(' after 'pre'}}
int use_specialized() { return specialized(1) + specialized(1L) + specialized('a'); }

// Members of classes, in the class (the specifier is read again when the
// class is complete, and the recovery of the parser diagnoses what follows).
struct Declared {
  int m(int a) pre a > 1; // expected-error 1+ {{expected '(' after 'pre'}} expected-error 0+ {{expected ';' at end of declaration list}}
};
int Declared::m(int a) { return a; }

template <class T> struct Holder {
  int m(T a) pre a > 1; // expected-error 1+ {{expected '(' after 'pre'}} expected-error 0+ {{expected ';' at end of declaration list}}
};
template <class T> int Holder<T>::m(T a) { return a; }
int use_holder() { return Holder<int>().m(1); }

struct Templated {
  template <class U> int m(U a) pre a > 1; // expected-error 1+ {{expected '(' after 'pre'}} expected-error 0+ {{expected ';' at end of declaration list}}
};
template <class U> int Templated::m(U a) { return a; }
int use_templated() { return Templated().m(1); }
