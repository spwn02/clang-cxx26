// RUN: %clang_analyze_cc1 -std=c++26 -analyzer-checker=core -verify %s
// RUN: %clang_analyze_cc1 -std=c++26 -fcontract-evaluation-semantic=observe -analyzer-checker=core -verify %s
// RUN: %clang_analyze_cc1 -std=c++26 -fcontract-evaluation-semantic=ignore -analyzer-checker=core -verify %s
// RUN: %clang_analyze_cc1 -std=c++29 -analyzer-checker=core -verify %s

// The result name of a postcondition is captured by a lambda in the predicate
// like a variable is ([dcl.contract.res], [expr.prim.lambda.capture]): the call
// operator of the lambda is analyzed as a function of its own, and the name of
// the result in it denotes the capture, not a declaration that the analyzer
// has no storage for. It was not supported ("Support for this Decl not
// implemented") and aborted the analyzer.

int by_reference(const int q) post(r : [&](auto v) { return r + v > 0; }(1)) { return q; }
int by_copy(const int q) post(r : [r](auto v) { return r + v > 0; }(1)) { return q; }
int by_default_copy(const int q) post(r : [=](auto v) { return r + v > 0; }(1)) { return q; }
int by_init(const int q) post(r : [x = r](auto v) { return x + v > 0; }(1)) { return q; }
int not_generic(const int q) post(r : [&](int v) { return r + v > 0; }(1)) { return q; }
int nested(const int q) post(r : [&](auto v) { return [&](auto w) { return r + v + w > 0; }(1); }(1)) { return q; }

template <class T> T in_template(const T q) post(r : [&](auto v) { return r + v > 0; }(1)) { return q; }
template <class T> auto deduced(const T q) post(r : [&](auto v) { return r + v > 0; }(1)) { return q; }

int use(int i) {
  int total = by_reference(1) + by_copy(1) + by_default_copy(1) + by_init(1) +
              not_generic(1) + nested(1) + in_template(1) + deduced(1) + i;
  return total;
}

// What the analysis reports is not changed by the predicate that holds the
// capture.
int dereference(const int q) post(r : [&](auto v) { return r + v > 0; }(1)) {
  int *p = nullptr;
  return *p + q; // expected-warning {{Dereference of null pointer}}
}
