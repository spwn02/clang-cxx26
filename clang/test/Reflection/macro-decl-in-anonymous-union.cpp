// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// A declaration macro can declare the members of an anonymous union. What it
// expands to is checked as the other members are.

#include <meta>

__macro member() { return ^^{ int a = 1; }; }
__macro function() { return ^^{ void f(); }; }

struct InClass { union { member!(); float other; }; };
static_assert(InClass().a == 1 && sizeof(InClass) == sizeof(int));

template <class T> struct InTemplate {
  union { member!(); float other; };
  constexpr int get() const { return a; }
};
static_assert(InTemplate<int>().get() == 1);

// Not if the expansion waits for the instantiation: the names that it would
// declare cannot be found in the class around the union.
__macro dependent(int) { return ^^{ int a = 1; }; }
template <class T> struct Waits {
  union {
    dependent!(sizeof(T)); // expected-error {{anonymous union can only contain non-static data members}}
    float other;
  };
};

struct Wrong {
  union {
    function!(); // expected-error {{functions cannot be declared in an anonymous union}}
    int x;
  };
};
