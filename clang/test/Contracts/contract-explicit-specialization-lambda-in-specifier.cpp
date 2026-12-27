// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=expected,cxx26 %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify=expected,cxx29 %s

// The function-contract-specifier-seq of a declaration is parsed with the
// declarator, before the function is made, and a lambda, a do-expression or a
// match in it parses statements: the end of a statement frees the template-ids
// that are annotated so far, among them the name of the declarator of an
// explicit specialization of a function template ('f<char>'), which the
// function is declared with after the specifier. The function was declared
// with what was freed: it had the location of something else (the note that
// points at its definition came out on another line), and the analysis of a
// definition asserted when the location was not a location at all
// (SourceManager::getFileIDLoaded, from AnalysisBasedWarnings::IssueWarnings).
// Only the location of the function was affected; what the contracts compute was
// not, so there is no runnable test of it.

// A lambda in the specifier.
template <class T> int lam(T q) { return q; }
template <> int lam<char>(char q) pre([](char a) { return a > 1; }(q)) { return q; } // expected-note {{previous definition is here}}
template <> int lam<char>(char q) { return 0; } // expected-error {{redefinition of 'lam<char>'}}

// The specifier declared, and written again on the definition: the definition
// is the one that the note points at.
template <class T> int rep(T q) { return q; }
template <> int rep<char>(char q) pre([](char a) { return a > 1; }(q));
template <> int rep<char>(char q) pre([](char a) { return a > 1; }(q)) { return q; } // expected-note {{previous definition is here}}
template <> int rep<char>(char q) { return 0; } // expected-error {{redefinition of 'rep<char>'}}

// A postcondition with a lambda, that is given the result.
template <class T> int pst(T q) { return q; }
template <> int pst<char>(char q) post(r : [](char a) { return a > 1; }(r)) { return q; } // expected-note {{previous definition is here}}
template <> int pst<char>(char q) { return 0; } // expected-error {{redefinition of 'pst<char>'}}

// A lambda that is not declared in a scope of its own: the specialization of a
// member function template.
struct M {
  template <class T> int mem(T q) { return q; }
};
template <> int M::mem<char>(char q) pre([](char a) { return a > 1; }(q)) { return q; } // expected-note {{previous definition is here}}
template <> int M::mem<char>(char q) { return 0; } // expected-error {{redefinition of 'mem<char>'}}

#if __cplusplus >= 202900L
// A do-expression with a variable, and a match with a binding.
template <class T> int dox(T q) { return q; }
template <> int dox<char>(char q) pre(do { int z = q; do_return z > 1; }) { return q; } // cxx29-note {{previous definition is here}}
template <> int dox<char>(char q) { return 0; } // cxx29-error {{redefinition of 'dox<char>'}}

template <class T> int mat(T q) { return q; }
template <> int mat<char>(char q) pre(match (q) { case 0 => false; case char w => w > 1; }) { return q; } // cxx29-note {{previous definition is here}}
template <> int mat<char>(char q) { return 0; } // cxx29-error {{redefinition of 'mat<char>'}}
#endif
