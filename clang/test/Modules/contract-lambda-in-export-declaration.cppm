// A lambda in the predicate of a function contract specifier of a function that
// is declared in an export declaration or a linkage specification, which are
// transparent contexts: its closure type is declared in the context around
// them, and the contract scope that the lambda looks for (it names a capture
// default, which is not allowed in a lambda that is not in a function) is the
// one of the context that the contract was pushed in. The capture-default of
// the lambda was diagnosed as one of a lambda that is not local, and the
// capture of the result name by copy, when the walk from the lambda to the
// variable never met the context that the result name is declared in, asserted
// (Sema::tryCaptureVariable).

// RUN: %clang_cc1 -std=c++26 -emit-module-interface -verify -o %t.pcm %s
// RUN: %clang_cc1 -std=c++29 -emit-module-interface -verify -o %t29.pcm %s

// expected-no-diagnostics

export module M;

export int da(const int q) pre([&] { return q > 0; }()) { return q; }
export int db(const int q) pre([=] { return q > 0; }()) { return q; }
export int dc(const int q) post(r : [&] { return r > q; }()) { return q + 1; }
export int dd(const int q) post(r : [=] { return r > q; }()) { return q + 1; }
export int de(const int q) post(r : [r] { return r > 0; }()) { return q; }
export int df(const int q) post(r : [&r] { return r > 0; }()) { return q; }
export int dg(const int q) post(r : [&] { return r > 0; }()) { return q; }
export template <class T> T dt(const T q) post(r : [r] { return r > 0; }()) { return q; }
export auto dx(const int q) post(r : [&] { return r > 0; }()) { return q; }

export {
int ea(const int q) pre([&] { return q > 0; }()) { return q; }
int eb(const int q) post(r : [r] { return r > 0; }()) { return q; }
}

export extern "C++" {
int fa(const int q) pre([=] { return q > 0; }()) { return q; }
int fb(const int q) post(r : [&r] { return r > 0; }()) { return q; }
}

extern "C" {
int ga(const int q) pre([&] { return q > 0; }()) { return q; }
int gb(const int q) post(r : [r] { return r > 0; }()) { return q; }
}

extern "C++" {
int ha(const int q) pre([&] { return q > 0; }()) { return q; }
}

export namespace N {
int na(const int q) pre([&] { return q > 0; }()) { return q; }
int nb(const int q) post(r : [r] { return r > 0; }()) { return q; }
}
