// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// Whether control falls off the end of the body can depend on what is
// substituted: the instantiation tells then.

struct Dies { [[noreturn]] static void end(); };
struct Lives { static void end(); };

template <class T> int coveredByBinding(T x) {
  return do -> int { match (x) { case 7 => { do_return 0; } case int m => { do_return m; } } };
}
template <class T> int bindingOfType(T x) {
  return do -> int { match (x) { case T m => { do_return m; } } };
}
template <class T> int ofConstexprIf(T x) {
  return do -> int { if constexpr (sizeof(T) == 4) { do_return 1; } }; // expected-error {{control may fall off the end of do-expression}}
}
template <class T> int ofIf(T x) {
  return do -> int { if (sizeof(T) == 4) do_return 1; }; // expected-error {{control may fall off the end of do-expression}}
}
template <class T> int ofLoop(T x) {
  return do -> int { while (sizeof(T) == 4) { if (x) do_return 1; } }; // expected-error {{control may fall off the end of do-expression}}
}
template <class T> int ofCall(bool b) {
  return do -> int { if (b) do_return 1; T::end(); }; // expected-error {{control may fall off the end of do-expression}}
}
int use = coveredByBinding(1) + bindingOfType(1) + ofConstexprIf(1) + ofIf(1) + ofLoop(1) + ofCall<Dies>(true);
int bad = ofConstexprIf('a') + // expected-note {{in instantiation of}}
          ofIf('a') +          // expected-note {{in instantiation of}}
          ofLoop('a') +        // expected-note {{in instantiation of}}
          ofCall<Lives>(true); // expected-note {{in instantiation of}}

// It falls off for every argument.
template <class T> int always(T x) {
  return do -> int { if (x == 1) do_return 1; }; // expected-error {{control may fall off the end of do-expression}}
}
