// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// A parameter is const in the predicate of a function contract specifier of a
// function that is declared in a linkage specification: the context in which
// the contract is pushed is the linkage specification, which
// DeclContext::Encloses does not find (it is transparent), so the parameter
// was not const there. The same in an export declaration (modules/).

int plain(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
extern "C++" {
int in_cxx_linkage(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
}
extern "C" {
int in_c_linkage(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
}
extern "C" int c_linkage(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
extern "C++" int cxx_linkage(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
extern "C++" {
extern "C" {
int nested_linkage(int q) post(r : ++r > 0) { return q; } // expected-error {{cannot assign to variable 'r' because it is considered 'const' inside of a contract}}
}
}
namespace N {
extern "C++" {
int in_namespace(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
}
}
struct S {
  int member(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
};
template <class T>
int templated(T q) pre(++q > 0) { return 0; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
extern "C++" {
template <class T>
int templated_in_linkage(T q) pre(++q > 0) { return 0; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
}
// What is declared in the specification is not const.
extern "C++" {
int declared_inside(int q) pre([](int a) { int k = a; return ++k > 0; }(q)) { return q; }
}
int use() { return templated(1) + templated_in_linkage(1); } // expected-note {{in instantiation of function template specialization 'templated<int>' requested here}} expected-note {{in instantiation of function template specialization 'templated_in_linkage<int>' requested here}}
