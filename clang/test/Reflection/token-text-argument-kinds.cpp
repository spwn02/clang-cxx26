// RUN: %clang_cc1 -std=c++29 -fsyntax-only -Wno-unused-value -verify %s

// The functions that make tokens from text read narrow characters. A wide
// literal and an object of incomplete type crashed.

namespace std::meta {
using info = decltype(^^int);
struct token_sequence { info i; };
template <class... T> consteval token_sequence tokenize(T &&...);
}
using std::meta::tokenize;

struct Incomplete; // expected-note {{forward declaration of 'Incomplete'}}
extern Incomplete inc;

template <class T> struct Text {
  static constexpr char text[] = "a";
  constexpr const char *data() const { return text; }
  constexpr unsigned long size() const { return 1; }
};
extern const Text<int> declared;
constexpr const wchar_t *wide = L"a";

consteval int f() {
  tokenize("a", u8"b", 1, 'c');
  tokenize(L"a"); // expected-error {{must be a string literal or an object with 'data()' and 'size()' member functions}}
  tokenize("a", u"b"); // expected-error {{must be a string literal or}}
  tokenize(U"a"); // expected-error {{must be a string literal or}}
  tokenize(wide); // expected-error {{must be a string literal or}}
  tokenize("a", inc); // expected-error {{incomplete type 'Incomplete'}}
  return 0;
}
// Nothing else completes the class template.
decltype(tokenize(declared)) *unused;
