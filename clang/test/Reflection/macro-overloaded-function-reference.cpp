// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 -Xclang -verify %s
// expected-no-diagnostics

// An expression macro whose expansion names an overload set, converted to a
// function pointer (or reference, or member pointer). The invocation stands
// for its expansion, but FixOverloadedFunctionReference did not look through
// it and reached its llvm_unreachable. Each case crashed on its own.

#include <__meta/token_locations.h>
using std::meta::token_sequence;

int ovl(int);
int ovl(double);
template <class T> int tf(T);
struct S {
  int mf(int);
  int mf(double);
  static int sf(int);
  static int sf(char);
};

__macro plain_hole(token_sequence ts) { return ^^{ \(ts[0]) }; }
__macro whole(token_sequence ts = ^^{}) { return ^^{ \(ts) }; }

constexpr int (*q)(double) = plain_hole!(ovl);
static_assert(q == static_cast<int (*)(double)>(ovl));
constexpr int (*r)(double) = &plain_hole!(ovl);
static_assert(r == static_cast<int (*)(double)>(ovl));

void take(int (*)(double));
void pass_as_argument() { take(plain_hole!(ovl)); }

int call_result = plain_hole!(ovl)(1.0);
auto cast_result = static_cast<int (*)(double)>(plain_hole!(ovl));
int (*parenthesized)(double) = (plain_hole!(ovl));
int (&reference)(double) = plain_hole!(ovl);

template <class T> int (*pick())(double) { return plain_hole!(ovl); }
int (*picked)(double) = pick<int>();

int call_member(S s) { return whole!(s.mf)(1.0); }
int (*function_template)(int) = whole!(tf<int>);
int (S::*member_pointer)(double) = whole!(&S::mf);
int (*static_member)(char) = whole!(S::sf);

// A conversion that selects the other overload.
int (*other_overload)(int) = plain_hole!(ovl);
