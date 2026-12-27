// RUN: %clang_analyze_cc1 -std=c++26 -analyzer-checker=core -verify %s
// RUN: %clang_analyze_cc1 -std=c++26 -fcontract-evaluation-semantic=observe -analyzer-checker=core -verify %s
// RUN: %clang_analyze_cc1 -std=c++29 -analyzer-checker=core -verify %s

// A generic lambda in the postcondition of a function whose return type is
// deduced names the result, which has no type until the body of the function
// is parsed. A call of the lambda made a specialization of its call operator
// with the result as it was (a placeholder, not a type) in its body. The
// predicate is built again with the type, with another lambda, and the
// specialization of the first stayed: it was analyzed as a function. The
// analyzer made an aggregate of what it had for the result (an object that is
// not a value of a type), and aborted ('CompoundValData' with a type that is
// not a record). The lambda is not complete before the predicate is built
// again (it is not called before), so that there is no specialization of the
// first.

struct Q { int a, b; };

auto init_local(const int q) post(r : [&](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
auto init_temporary(const int q) post(r : [&](auto z) { return Q{r, z}.a > 0; }(1)) { return q; }
auto init_designated(const int q) post(r : [&](auto z) { return Q{.a = r, .b = z}.a > 0; }(1)) { return q; }
auto init_twice(const int q) post(r : [&](auto z) { return Q{r, r}.a > 0; }(1)) { return q; }
auto init_compound_literal(const int q) post(r : [&](auto z) { return ((Q){r, z}).a > 0; }(1)) { return q; }
auto init_binding(const int q) post(r : [&](auto z) { auto [a, b] = Q{r, z}; return a > 0; }(1)) { return q; }
auto init_array(const int q) post(r : [&](auto z) { int a[2] = {r, z}; return a[0] > 0; }(1)) { return q; }
auto init_scalar(const int q) post(r : [&](auto z) { int x{r}; return x > z; }(1)) { return q; }

// By copy: the capture default, the capture that is written, an init-capture.
auto copy_default(const int q) post(r : [=](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
auto copy_written(const int q) post(r : [r](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
auto copy_init(const int q) post(r : [x = r](auto z) { Q s{x, z}; return s.a > 0; }(1)) { return q; }

// A lambda in the lambda, and in the lambda that is not generic.
auto nested(const int q) post(r : [&](auto z) { return [&](auto w) { Q s{r, w}; return s.a > z; }(1); }(1)) { return q; }
auto not_generic(const int q) post(r : [&](int z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
auto in_requires(const int q) post(r : [&](auto z) requires true { Q s{r, z}; return s.a > 0; }(1)) { return q; }

// The function is a template, and a member.
template <class T> auto in_template(const T q) post(r : [&](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
template <class T> auto in_template_binding(const T q) post(r : [&](auto z) { auto [a, b] = Q{r, z}; return a > 0; }(1)) { return q; }
struct S {
  auto member(const int q) post(r : [&](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
  template <class T> auto member_template(const T q) post(r : [&](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
};

int use(int i) {
  S s;
  return init_local(1) + init_temporary(1) + init_designated(1) + init_twice(1) +
         init_compound_literal(1) + init_binding(1) + init_array(1) + init_scalar(1) +
         copy_default(1) + copy_written(1) + copy_init(1) + nested(1) + not_generic(1) +
         in_requires(1) + in_template(1) + in_template_binding(1) + s.member(1) +
         s.member_template(1) + i;
}

// What the analysis reports is not changed by the predicate that holds them.
auto dereference(const int q) post(r : [&](auto z) { Q s{r, z}; return s.a > 0; }(1)) {
  int *p = nullptr;
  return *p + q; // expected-warning {{Dereference of null pointer}}
}
