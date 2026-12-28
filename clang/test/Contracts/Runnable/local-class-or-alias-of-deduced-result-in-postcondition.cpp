// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t/a
// RUN: %t/a
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o
// RUN: %t/o

// The result of a function whose return type is deduced has no type while the
// postcondition is parsed, which is before the body. A class or an alias that
// the predicate declares and that names the result (`decltype(r) v;`) was a
// type like any other of the function, without a layout: the compiler crashed
// when the predicate made an object of it. The contract is built again when the
// return type is known, and the class is as the one of a template until then.

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

#define EXPECT(CALL, VIOLATIONS)                                               \
  do {                                                                         \
    int Before = violations;                                                   \
    (void)(CALL);                                                              \
    if (violations - Before != (VIOLATIONS)) {                                 \
      ++failed;                                                                \
      printf("FAIL line %d: %s: %d violations, wanted %d\n", __LINE__, #CALL,  \
             violations - Before, (VIOLATIONS));                               \
    }                                                                          \
  } while (0)

auto member_of_the_type(const int q)
    post(r : [&] { struct L { decltype(r) v; int g() { return v; } }; return L{r}.g() > 0; }()) { return q; }
auto object_only(const int q)
    post(r : [&] { struct L { decltype(r) v; }; return L{r}.v > 0; }()) { return q; }
auto parameter_of_a_member(const int q)
    post(r : [&] { struct L { int g(decltype(r) x) { return x; } }; return L{}.g(r) > 0; }()) { return q; }
auto alias(const int q)
    post(r : [&] { using X = decltype(r); X v = r; return v > 0; }()) { return q; }
auto in_a_do_expression(const int q)
    post(r : do { struct L { decltype(r) v; int g() { return v; } }; do_return L{r}.g() > 0; }) { return q; }
auto names_nothing_of_the_result(const int q)
    post(r : [&] { struct L { int g() { return 1; } }; return L{}.g() > 0 && r > 0; }()) { return q; }
auto in_a_generic_lambda(const int q)
    post(r : [&](auto) { struct L { decltype(r) v; int g() { return v; } }; return L{r}.g() > 0; }(0)) { return q; }
template <class T> auto in_a_template(const T q)
    post(r : [&] { struct L { decltype(r) v; int g() { return v; } }; return L{r}.g() > 0; }()) { return q; }
auto enumeration(const long q)
    post(r : [&] { enum { size = sizeof(r) }; return size == sizeof(long) && r > 0; }()) { return q; }

int main() {
  EXPECT(member_of_the_type(1), 0);
  EXPECT(member_of_the_type(-1), 1);
  EXPECT(object_only(1), 0);
  EXPECT(object_only(-1), 1);
  EXPECT(parameter_of_a_member(1), 0);
  EXPECT(parameter_of_a_member(-1), 1);
  EXPECT(alias(1), 0);
  EXPECT(alias(-1), 1);
  EXPECT(in_a_do_expression(1), 0);
  EXPECT(in_a_do_expression(-1), 1);
  EXPECT(names_nothing_of_the_result(1), 0);
  EXPECT(names_nothing_of_the_result(-1), 1);
  EXPECT(in_a_generic_lambda(1), 0);
  EXPECT(in_a_generic_lambda(-1), 1);
  EXPECT(in_a_template(1), 0);
  EXPECT(in_a_template(-1), 1);
  EXPECT(enumeration(1), 0);
  EXPECT(enumeration(-1), 1);
  EXPECT(in_a_template(1L), 0);
  EXPECT(in_a_template((signed char)-1), 1);
  return failed;
}
