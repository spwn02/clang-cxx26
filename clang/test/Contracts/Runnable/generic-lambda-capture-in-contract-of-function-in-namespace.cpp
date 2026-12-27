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

// A generic lambda in the contract of a function that is declared in a
// namespace, or with a qualified name: the capture of a parameter is made when
// the call operator is instantiated, so the parameter has to be recorded as
// something the lambda may capture where the lambda is parsed. The parameters
// of a declarator are in the translation unit until the function is made, and
// the context the specifier is pushed in is the namespace (or the class that
// the qualified name enters): the parameter was taken for one that is not the
// function's, nothing was recorded, and code generation asserted
// (CodeGenFunction::EmitDeclRefLValue, a reference to a variable of a function
// that is not the one that is emitted).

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

namespace N {
// 1 + q > 0 holds for q >= 0.
int ref(const int q) pre([&](auto a) { return a + q > 0; }(1)) { return q; }
int copy(const int q) pre([=](auto a) { return a + q > 0; }(1)) { return q; }
// A generic lambda in a generic lambda.
int nested(const int q)
    pre([&](auto a) { return [&](auto b) { return a + b + q > 0; }(1); }(1)) {
  return q;
}
// A postcondition: the result is q, so r + v > 0 holds for q >= 0.
int post_ref(const int q) post(r : [&](auto v) { return r + v > 0; }(1)) {
  return q;
}
} // namespace N

// An inline namespace and a namespace inside a namespace.
namespace Outer {
inline namespace Inline {
int ref(const int q) pre([&](auto a) { return a + q > 0; }(1)) { return q; }
} // namespace Inline
namespace Inner {
int ref(const int q) pre([&](auto a) { return a + q > 0; }(1)) { return q + 1; }
} // namespace Inner
} // namespace Outer

// Declared in a namespace, defined with a qualified name.
namespace N {
int later(const int q) pre([&](auto a) { return a + q > 0; }(1));
}
int N::later(const int q) pre([&](auto a) { return a + q > 0; }(1)) { return q; }

// The explicit specialization of a member of a class template: the declarator
// names the class (the context that the specifier is pushed in).
template <class T> struct S {
  int f(const T q) { return q; }
  int g(const T q) pre([&](auto a) { return a + q > 0; }(1));
};
template <>
int S<int>::f(const int q) pre([&](auto a) { return a + q > 0; }(1)) {
  return q;
}
// Defined out of line, with a qualified name.
template <class T>
int S<T>::g(const T q) pre([&](auto a) { return a + q > 0; }(1)) {
  return q;
}

// A non-generic class that the qualified name enters.
struct C {
  int m(const int q) pre([&](auto a) { return a + q > 0; }(1));
};
int C::m(const int q) pre([&](auto a) { return a + q > 0; }(1)) { return q; }

// A member of a class that is nested in a class that the qualified name enters,
// a constructor, an operator, a function with C language linkage.
namespace N {
struct Outer {
  struct Nested {
    int f(const int q) pre([&](auto a) { return a + q > 0; }(1));
  };
};
int Outer::Nested::f(const int q) pre([&](auto a) { return a + q > 0; }(1)) {
  return q;
}
struct Ctor {
  Ctor(const int q) pre([&](auto a) { return a + q > 0; }(1)) : v(q) {}
  int v;
  int operator+(const int q) pre([&](auto a) { return a + q > 0; }(1));
};
int Ctor::operator+(const int q) pre([&](auto a) { return a + q > 0; }(1)) {
  return v + q;
}
extern "C" int c_linkage(const int q) pre([&](auto a) { return a + q > 0; }(1)) {
  return q;
}
} // namespace N

int main() {
  EXPECT(N::Outer::Nested().f(3), 3, 0);
  EXPECT(N::Ctor(3).v, 3, 0);
  EXPECT(N::Ctor(3) + 4, 7, 0);
  EXPECT(N::c_linkage(3), 3, 0);
  EXPECT(N::ref(3), 3, 0);
  EXPECT(N::copy(3), 3, 0);
  EXPECT(N::nested(3), 3, 0);
  EXPECT(N::post_ref(3), 3, 0);
  EXPECT(Outer::ref(3), 3, 0);
  EXPECT(Outer::Inline::ref(3), 3, 0);
  EXPECT(Outer::Inner::ref(3), 4, 0);
  EXPECT(N::later(3), 3, 0);
  EXPECT(S<int>().f(3), 3, 0);
  EXPECT(S<int>().g(3), 3, 0);
  EXPECT(S<long>().g(3), 3, 0);
  EXPECT(C().m(3), 3, 0);
  // q == 0: 1 + 0 > 0 holds.
  EXPECT(N::ref(0), 0, 0);
#if VIOLATING_CALLS
  // q == -1: 1 + -1 > 0 does not hold; one assertion, one violation each.
  EXPECT(N::Outer::Nested().f(-1), -1, V(1));
  EXPECT(N::Ctor(-1).v, -1, V(1));
  EXPECT(N::Ctor(3) + -4, -1, V(1));
  EXPECT(N::c_linkage(-1), -1, V(1));
  EXPECT(N::ref(-1), -1, V(1));
  EXPECT(N::copy(-1), -1, V(1));
  EXPECT(N::nested(-2), -2, V(1)); // 1 + 1 + -2 > 0 does not hold
  EXPECT(N::post_ref(-1), -1, V(1));
  EXPECT(Outer::Inner::ref(-1), 0, V(1));
  EXPECT(N::later(-1), -1, V(1));
  EXPECT(S<int>().f(-1), -1, V(1));
  EXPECT(S<int>().g(-1), -1, V(1));
  EXPECT(S<long>().g(-1), -1, V(1));
  EXPECT(C().m(-1), -1, V(1));
#endif
  return failed != 0;
}
