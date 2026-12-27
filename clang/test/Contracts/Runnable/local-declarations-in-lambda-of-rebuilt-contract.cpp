// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=ignore -DSEM_IGNORE %s -o %t/ignore
// RUN: %t/ignore
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -DSEM_OBSERVE %s -o %t/observe
// RUN: %t/observe
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=enforce %s -o %t/enforce
// RUN: %t/enforce
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=quick_enforce %s -o %t/quick
// RUN: %t/quick
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -DSEM_OBSERVE -O2 %s -o %t/observe29
// RUN: %t/observe29

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

// The functions with a contract that does not hold are called only when the
// semantic does not end the program: ignore does not evaluate the predicate
// (no violation), observe reports it and goes on.
#if defined(SEM_IGNORE)
#define VIOLATING_CALLS 1
#define V(N) 0
#elif defined(SEM_OBSERVE)
#define VIOLATING_CALLS 1
#define V(N) N
#else
#define VIOLATING_CALLS 0
#define V(N) 0
#endif

#define EXPECT(CALL, VALUE, VIOLATIONS)                                       \
  do {                                                                        \
    int Before = violations;                                                  \
    int Got = (CALL);                                                         \
    if (Got != (VALUE) || violations - Before != (VIOLATIONS)) {              \
      ++failed;                                                               \
      printf("FAIL line %d: %s: got %d with %d violations, wanted %d with "   \
             "%d\n",                                                          \
             __LINE__, #CALL, Got, violations - Before, (VALUE),              \
             (VIOLATIONS));                                                   \
    }                                                                         \
  } while (0)

// A generic lambda in the postcondition of a function whose return type is
// deduced names the result, which has no type until the body of the function is
// parsed: the predicate is built again with the type. What the lambda declares
// in its body (a class with a member function, an enumeration, an alias, the
// names of a structured binding that is a pack) is declared again with it, and
// what names them in the lambda that is built again names the new ones. The
// result that is the member of an aggregate, in a lambda that is called with
// the type of the result as it is built.

struct Q { int a, b; };

// 1 + r > 0 holds for r >= 0.
auto local_class(const int q) post(r : [&](auto z) { struct L { int a; int g() const { return a; } }; return L{z}.g() + r > 0; }(1)) { return q; }
auto local_class_field(const int q) post(r : [&](auto z) { struct L { int a; }; return L{1}.a + r > 0; }(1)) { return q; }
auto local_enum(const int q) post(r : [&](auto z) { enum E { A = 1, B }; return B > A && r > 0; }(1)) { return q; }
auto local_alias(const int q) post(r : [&](auto z) { using I = int; I k = z; return k + r > 0; }(1)) { return q; }
auto local_class_by_copy(const int q) post(r : [=](auto z) { struct L { int a; int g() const { return a; } }; return L{z}.g() + r > 0; }(1)) { return q; }
auto local_class_nested(const int q) post(r : [&](auto z) { return [&](auto w) { struct L { int a; }; return L{w}.a + r > 0; }(1); }(1)) { return q; }
template <class T> auto local_class_template(const T q) post(r : [&](auto z) { struct L { int a; int g() const { return a; } }; return L{z}.g() + r > 0; }(1)) { return q; }

// The aggregates: r > 0, r > 0, r > 1, r + 1 > 0.
auto aggregate_local(const int q) post(r : [&](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }
auto aggregate_temporary(const int q) post(r : [&](auto z) { return Q{r, z}.a > 0; }(1)) { return q; }
auto aggregate_designated(const int q) post(r : [&](auto z) { return Q{.a = r, .b = z}.b + r > 1; }(1)) { return q; }
auto aggregate_twice(const int q) post(r : [&](auto z) { return Q{r, r}.b > z; }(1)) { return q; }
auto aggregate_binding(const int q) post(r : [&](auto z) { auto [a, b] = Q{r, z}; return a + b > 0; }(1)) { return q; }
template <class T> auto aggregate_template(const T q) post(r : [&](auto z) { Q s{r, z}; return s.a > 0; }(1)) { return q; }

// The names of a structured binding that are a pack: r + 2 > 2 holds for r > 0.
template <class T> auto binding_pack(const T q) post(r : [&] { auto [...xs] = Q{(int)r, 2}; return (xs + ...) > 2; }()) { return q; }
auto binding_pack_generic(const int q) post(r : [&](auto z) { auto [...xs] = Q{r, z}; return (xs + ...) > 1; }(1)) { return q; }
template <class T> auto binding_pack_nested(const T q) post(r : [&] { auto [a, ...xs] = Q{(int)r, 2}; return (xs + ... + a) > 2; }()) { return q; }

int main() {
  EXPECT(local_class(3), 3, 0);
  EXPECT(local_class_field(3), 3, 0);
  EXPECT(local_enum(3), 3, 0);
  EXPECT(local_alias(3), 3, 0);
  EXPECT(local_class_by_copy(3), 3, 0);
  EXPECT(local_class_nested(3), 3, 0);
  EXPECT(local_class_template(3), 3, 0);
  EXPECT(aggregate_local(3), 3, 0);
  EXPECT(aggregate_temporary(3), 3, 0);
  EXPECT(aggregate_designated(3), 3, 0);
  EXPECT(aggregate_twice(3), 3, 0);
  EXPECT(aggregate_binding(3), 3, 0);
  EXPECT(aggregate_template(3), 3, 0);
  EXPECT(binding_pack(3), 3, 0);
  EXPECT(binding_pack_generic(3), 3, 0);
  EXPECT(binding_pack_nested(3), 3, 0);
  // The boundaries that hold.
  EXPECT(local_class(0), 0, 0);       // 1 + 0 > 0
  EXPECT(aggregate_binding(0), 0, 0); // 0 + 1 > 0
  EXPECT(aggregate_twice(2), 2, 0);   // 2 > 1
  EXPECT(binding_pack_generic(1), 1, 0);
#if VIOLATING_CALLS
  // One assertion, one violation each.
  EXPECT(local_class(-1), -1, V(1));        // 1 + -1 > 0
  EXPECT(local_class_field(-1), -1, V(1));
  EXPECT(local_enum(0), 0, V(1));           // r > 0
  EXPECT(local_alias(-1), -1, V(1));
  EXPECT(local_class_by_copy(-1), -1, V(1));
  EXPECT(local_class_nested(-1), -1, V(1));
  EXPECT(local_class_template(-1), -1, V(1));
  EXPECT(aggregate_local(0), 0, V(1));      // r > 0
  EXPECT(aggregate_temporary(-1), -1, V(1));
  EXPECT(aggregate_designated(0), 0, V(1)); // 1 + 0 > 1
  EXPECT(aggregate_twice(1), 1, V(1));      // 1 > 1
  EXPECT(aggregate_binding(-1), -1, V(1));  // -1 + 1 > 0
  EXPECT(aggregate_template(0), 0, V(1));
  EXPECT(binding_pack(0), 0, V(1));         // 0 + 2 > 2
  EXPECT(binding_pack(-1), -1, V(1));
  EXPECT(binding_pack_generic(0), 0, V(1)); // 0 + 1 > 1
  EXPECT(binding_pack_nested(0), 0, V(1));
#endif
  return failed != 0;
}
