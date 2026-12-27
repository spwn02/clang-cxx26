// RUN: %clang_cc1 -std=c++26 -fsyntax-only -ast-dump %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -ast-dump %s | FileCheck %s

// A generic lambda in the postcondition of a function whose return type is
// deduced, that names the result (by reference, by copy, in a lambda in it):
// the result has no type until the body of the function is parsed, and the
// predicate is built again with it (with another lambda). A call of the lambda
// made a specialization of its call operator for the arguments with the result
// as it was in its body (a placeholder, not a type), and it stayed with the
// closure type of the lambda that is replaced, to be analyzed, emitted, and
// seen by whoever visits what is declared. The lambda that names the result is
// not complete before the predicate is built again, and is not called before:
// there is one specialization of the call operator for each lambda, the one of
// the predicate that is kept.

struct Q { int a, b; };

auto by_reference(const int q) post(r : [&](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
auto by_copy(const int q) post(r : [=](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
auto written(const int q) post(r : [r](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
auto temporary(const int q) post(r : [&](auto z) { return Q{r, z}.a > 0; }(1)) { return q; }
auto binding(const int q) post(r : [&](auto z) { auto [a, b] = Q{r, z}; return a > 0; }(1)) { return q; }
template <class T> auto in_template(const T q) post(r : [&](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
int use() {
  return by_reference(1) + by_copy(1) + written(1) + temporary(1) + binding(1) +
         in_template(1);
}

// One specialization for each of the six predicates, none after them.
// CHECK-COUNT-6: operator() 'bool (int) const' implicit_instantiation
// CHECK-NOT: operator() {{.*}} implicit_instantiation
