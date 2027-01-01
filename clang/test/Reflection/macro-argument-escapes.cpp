// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// The argument of an expression macro is a value of the program if the
// expansion has it, and only then.

#include <meta>

using std::meta::info;
struct S {};
struct W { info r; int n; };
constexpr info K = ^^S;
constexpr W KW{^^S, 3};
void byReference(const info &);
void byValue(info);
void ofClass(W);

__macro drops(auto r) { return ^^{ 1 }; }
__macro uses(auto r) { return ^^{ (byValue(\(r)), 1) }; }
__macro inMatch(auto r) { return ^^{ match (1) { case _ => (byValue(\(r)), 1); } }; }
__macro inMatchByReference(auto r) { return ^^{ match (1) { case _ => (byReference(\(as_lvalue(r))), 1); } }; }
__macro inMatchOfClass(auto r) { return ^^{ match (1) { case _ => (ofClass(\(r)), 1); } }; }
__macro inGuard(auto r) { return ^^{ match (1) { case _ if ((byValue(\(r)), true)) => 1; case _ => 2; } }; }
__macro inDo(auto r) { return ^^{ do { byValue(\(r)); do_return 1; } }; }

int f() {
  int s = drops!(^^S) + drops!(KW) + drops!(K);
  s += uses!(^^S);             // expected-error {{consteval-only value is only allowed in an immediate function context}}
  s += uses!(K);               // expected-error {{consteval-only value is only allowed in an immediate function context}}
  s += inMatch!(K);            // expected-error {{consteval-only value is only allowed in an immediate function context}}
  s += inDo!(K);               // expected-error {{consteval-only value is only allowed in an immediate function context}}
  s += inMatch!(^^S);          // expected-error {{consteval-only value is only allowed in an immediate function context}}
  s += inMatchByReference!(K); // expected-error {{consteval-only value is only allowed in an immediate function context}}
  s += inMatchOfClass!(KW);    // expected-error {{consteval-only value is only allowed in an immediate function context}}
  s += inGuard!(^^S);          // expected-error {{consteval-only value is only allowed in an immediate function context}}
  s += inDo!(^^S);             // expected-error {{consteval-only value is only allowed in an immediate function context}}
  return s;
}
