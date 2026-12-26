// A parameter is const in the predicate of a function contract specifier of a
// function that is declared in an export declaration, as it is in one that is
// not exported: the context in which the contract is pushed is the export
// declaration, which DeclContext::Encloses does not find (it is transparent).

// RUN: %clang_cc1 -std=c++26 -emit-module-interface -verify -o %t.pcm %s

export module M;

export int exported(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
export {
int in_export_block(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
int post_in_export_block(int q) post(r : ++r > 0) { return q; } // expected-error {{cannot assign to variable 'r' because it is considered 'const' inside of a contract}}
}
int not_exported(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
export extern "C++" {
int exported_linkage(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
}
export namespace N {
int in_namespace(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
}
export struct S {
  int member(int q) pre(++q > 0) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
};
