// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// An inner case condition is expanded while the handler that it is in is
// parsed, to find out what its alternatives are, and what is wrong is not told
// then. The definition of a class or of a function that is instantiated on the
// way is instantiated once: the errors in it were never told, and the program
// was accepted.

struct P { long a; int b; };
template <class T> struct S { static_assert(sizeof(T) == 1, "size"); T m; }; // #size
template <class T> constexpr auto call(T v) { return v.member; } // #call

int f(P p, long v) {
  if (case [0, int k] or [_, int k] = p) {
    if (case [0, auto w] or [auto w, 0] = p) {
      S<decltype(v)> a{v}; // #a
      return (int)a.m + k;
    }
  }
  return 0;
}
// expected-error@#size {{static assertion failed due to requirement 'sizeof(long) == 1': size}}
// expected-note@#size {{expression evaluates to}}
// expected-note@#a {{in instantiation of template class 'S<long>' requested here}}

int g(P p, long v) {
  if (case [0, int k] or [_, int k] = p) {
    if (case [0, auto w] or [auto w, 0] = p) {
      auto a = call(v); // #b
      return k;
    }
  }
  return 0;
}
// expected-error@#call {{member reference base type 'long' is not a structure or union}}
// expected-note@#b {{in instantiation of function template specialization 'call<long>' requested here}}

// The classes and the lambdas that the copies of the inner handler share.
int h1(P p) {
  if (case [0, int k] or [_, int k] = p) {
    if (case [0, auto w] or [auto w, 0] = p) {
      struct L { // #class
        static int g(decltype(w) q = "s") { return 1; } // #default
      };
      return L::g(); // #useDefault
    }
  }
  return 0;
}
// expected-error@#default {{cannot initialize a parameter of type 'decltype(w)' (aka 'int') with an lvalue of type 'const char[2]'}}
// expected-error@#default {{cannot initialize a parameter of type 'decltype(w)' (aka 'long') with an lvalue of type 'const char[2]'}}
// expected-note@#default 0+ {{}}
// expected-note@#class 0+ {{in instantiation of member class}}
// expected-note@#useDefault 0+ {{in instantiation of}}

int h2(P p) {
  if (case [0, auto k] or [auto k, 0] = p) {
    if (case [0, auto w] or [auto w, 0] = p) {
      return [](auto q) -> int { return q.foo; }(3); // #lambda
    }
  }
  return 0;
}
// expected-error@#lambda {{member reference base type 'int' is not a structure or union}}
// expected-note@#lambda {{in instantiation of function template specialization}}
// The copy for the other alternative calls the same lambda.
// expected-error@#lambda 0-1 {{no matching function for call to object of type}}
// expected-note@#lambda 0-1 {{candidate template ignored: substitution failure}}
