// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 -Xclang -verify %s

// An expression macro invocation that ends as an error expression, because its
// body reported a located error and supplied no recovery or a recovery that
// does not parse, keeps the raw token sequence arguments as children of the
// RecoveryExpr that stands for it. Instantiating the enclosing function
// template transformed that child, and the consteval-only check then reported
// it a second time, at each instantiation, after the located error.

#include <__meta/token_locations.h>
using std::meta::token_sequence;
namespace mx = std::meta::__x;

__macro clean_rec(token_sequence ts) {
  (void)mx::__error(ts[0], "clean rec failure");
  (void)mx::__recover(^^{ 0 });
  return ^^{ 0 };
}
__macro norec(token_sequence ts) {
  (void)mx::__error(ts[0], "norec failure");
  return ^^{ 0 };
}
__macro err_rec(token_sequence ts) {
  (void)mx::__error(ts[0], "err rec failure");
  (void)mx::__recover(^^{ ((void)marker_def, 0) });
  return ^^{ 0 };
}

template <class T> int f1() { return clean_rec!(a); } // expected-error {{clean rec failure}}
template <class T> int f2() { return norec!(b); } // expected-error {{norec failure}}
template <class T> int f4() { return err_rec!(d); } // expected-error {{err rec failure}} expected-error {{use of undeclared identifier 'marker_def'}} expected-note {{in expansion of expression macro 'err_rec'}}

int j1 = f1<int>();
int j2 = f2<int>();
int j4 = f4<int>();
