// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The error about a call without arguments had one value too few and crashed.
// The typing of a name in front of a call gets there: 'tokenpeek' is corrected
// to 'tokenize'.

namespace std::meta {
using info = decltype(^^int);
struct token_sequence { info i; };
template <class... T> consteval token_sequence tokenize(T &&...); // expected-note 0+ {{declared here}}
}
using namespace std::meta;

consteval int f() {
  tokenize(); // expected-error {{too few arguments to function call, expected at least 1, have 0}}
  std::meta::tokenize(); // expected-error {{too few arguments to function call, expected at least 1, have 0}}
  return 0;
}

struct Tokenizer {
  consteval int peek() const { return 0; }
  consteval int kind() const {
    tokenpeek(); // expected-error {{undeclared identifier 'tokenpeek'; did you mean 'tokenize'?}} expected-error {{too few arguments to function call, expected at least 1, have 0}}
    return 0;
  }
};
