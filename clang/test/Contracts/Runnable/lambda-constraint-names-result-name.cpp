// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a26
// RUN: %t/a26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t/a29
// RUN: %t/a29
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o29
// RUN: %t/o29

// The constraint of the call operator of a lambda-expression in a postcondition
// of a function template can name the result name of the function. It is
// satisfied or not for the result of the specialization that the predicate is
// instantiated for, whatever the other specializations of the function and
// whatever the order that they are instantiated in. (The lambda-expression
// that is a generic one is checked when it is called, and where the contract
// that is instantiated is not the scope that is current; the one that is not,
// when the function that it is the call operator of is referenced.)

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

#define EXPECT(CALL, VALUE, VIOLATIONS)                                       \
  do {                                                                        \
    int Before = violations;                                                  \
    int Got = (CALL);                                                         \
    if (Got != (VALUE) || violations - Before != (VIOLATIONS)) {              \
      ++failed;                                                               \
      printf("FAIL line %d: %s: got %d with %d violations, wanted %d with "   \
             "%d\\n",                                                          \
             __LINE__, #CALL, Got, violations - Before, (VALUE),              \
             (VIOLATIONS));                                                   \
    }                                                                         \
  } while (0)

template <class... L> struct Overload : L... { using L::operator()...; };
template <class... L> Overload(L...) -> Overload<L...>;

// 1 if the result is as wide as an int, 2 if it is not.
#define BY_SIZE(R)                                                            \
  Overload{[&](auto) requires (sizeof(R) == sizeof(int)) { return 1; },       \
           [&](auto) requires (sizeof(R) != sizeof(int)) { return 2; }}(0)

// The same function, instantiated for an int first and for a char second, and
// for a char first and an int second: the satisfaction of a constraint is
// cached by what it is checked for.
template <class T> T int_first(T t) post(r : BY_SIZE(r) == (sizeof(r) == sizeof(int) ? 1 : 2)) { return t; }
template <class T> T char_first(T t) post(r : BY_SIZE(r) == (sizeof(r) == sizeof(int) ? 1 : 2)) { return t; }
// The answer that is not the right one is a violation.
template <class T> T wrong(T t) post(r : BY_SIZE(r) == (sizeof(r) == sizeof(int) ? 2 : 1)) { return t; }

// The result type is deduced (the constraint is satisfied: a result that is
// deduced is an int, which is as wide as an int).
#define WIDE(R) [&](auto) requires (sizeof(R) == sizeof(int)) { return true; }(0)
template <class T> auto deduced(T t) post(r : WIDE(r)) { return t; }
auto deduced_int(int t) post(r : WIDE(r)) { return t; }
auto deduced_wrong(int t) post(r : !WIDE(r)) { return t; }

// A member of a class template, in the class and outside of it, and a member
// template.
template <class T> struct C {
  T in_class(T t) post(r : BY_SIZE(r) == (sizeof(r) == sizeof(int) ? 1 : 2)) { return t; }
  T outside(T t) post(r : BY_SIZE(r) == (sizeof(r) == sizeof(int) ? 1 : 2));
  template <class U> U member_template(U u) post(r : BY_SIZE(r) == (sizeof(r) == sizeof(int) ? 1 : 2)) { return u; }
};
template <class T> T C<T>::outside(T t) post(r : BY_SIZE(r) == (sizeof(r) == sizeof(int) ? 1 : 2)) { return t; }

// Two postconditions: each of the lambda-expressions names its own result name.
template <class T> T two_names(T t)
    post(r : BY_SIZE(r) == (sizeof(r) == sizeof(int) ? 1 : 2))
    post(s : BY_SIZE(s) == (sizeof(s) == sizeof(int) ? 1 : 2)) { return t; }

// A lambda-expression in the lambda-expression: the constraint of the inner one
// names the result.
template <class T> T nested(T t)
    post(r : [&](auto) { return Overload{[&](auto) requires (sizeof(r) == sizeof(int)) { return 1; },
                                         [&](auto) requires (sizeof(r) != sizeof(int)) { return 2; }}(0); }(0) ==
                 (sizeof(r) == sizeof(int) ? 1 : 2)) { return t; }

// The lambda-expressions are called in a function template that is instantiated
// at the end of the translation unit, after the scope of the contract is gone:
// the constraints are checked there.
template <class F, class G> int late(F f, G g) { return Overload{f, g}(0); }
template <class T> T at_the_end(T t)
    post(r : late([&](auto) requires (sizeof(r) == sizeof(int)) { return 1; },
                  [&](auto) requires (sizeof(r) != sizeof(int)) { return 2; }) == (sizeof(r) == sizeof(int) ? 1 : 2)) { return t; }

int main() {
  EXPECT(int_first(1), 1, 0);
  EXPECT(int_first('a'), 'a', 0);
  EXPECT(int_first(1L) == 1L, 1, 0);
  EXPECT(char_first('a'), 'a', 0);
  EXPECT(char_first(1), 1, 0);
  EXPECT(char_first(1L) == 1L, 1, 0);

  EXPECT(wrong(1), 1, 1);
  EXPECT(wrong('a'), 'a', 1);

  EXPECT(deduced(1), 1, 0);
  EXPECT(deduced_int(1), 1, 0);
  EXPECT(deduced_wrong(1), 1, 1);

  C<int> ci;
  C<char> cc;
  EXPECT(ci.in_class(1), 1, 0);
  EXPECT(cc.in_class('a'), 'a', 0);
  EXPECT(ci.outside(1), 1, 0);
  EXPECT(cc.outside('a'), 'a', 0);
  EXPECT(ci.member_template(1), 1, 0);
  EXPECT(ci.member_template('a'), 'a', 0);
  EXPECT(cc.member_template(1L) == 1L, 1, 0);

  EXPECT(two_names(1), 1, 0);
  EXPECT(two_names('a'), 'a', 0);
  EXPECT(nested(1), 1, 0);
  EXPECT(nested('a'), 'a', 0);

  EXPECT(at_the_end(1), 1, 0);
  EXPECT(at_the_end('a'), 'a', 0);
  EXPECT(at_the_end(1L) == 1L, 1, 0);

  if (failed) {
    printf("%d failures\n", failed);
    return 1;
  }
  return 0;
}
