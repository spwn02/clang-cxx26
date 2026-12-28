// RUN: %check_clang_tidy -std=c++29 %s bugprone-std-namespace-modification %t

// The handler of an if statement whose case condition selects between
// alternatives (an or-pattern) is parsed once and copied for each alternative.
// A class that the handler declares, and that names what a copy declares again
// (the closure type of a lambda-expression of the handler), is declared again
// by the copies, and the class that was parsed is no longer in the body of the
// function. A class template specialization that the parsed code made names it
// (`Box<A>`), and the specializations are declarations that the checks match:
// the parents of the class were not found ("Tried to match orphan node").

struct Pair {
  int first;
  int second;
};

template <class C> struct Box {
  C *c;
};

int local_class_in_template_argument(Pair p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [v] { return v; };
    struct A {
      decltype(l) *x;
    };
    Box<A> z{};
    return v;
  }
  return 0;
}

namespace std {
// CHECK-MESSAGES: :[[@LINE+2]]:5: warning: modification of 'std' namespace can result in undefined behavior [bugprone-std-namespace-modification]
// CHECK-MESSAGES: :[[@LINE-2]]:11: note: 'std' namespace opened here
int modified;
}
