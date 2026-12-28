// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -emit-llvm -o /dev/null -Werror -DVALID_ONLY %s

// The check of the jumps of a function that is instantiated looks at the arms
// of a match that run, and not only at the arms as the template has them, whose
// jumps name the labels of the template (that was an assertion). A wrong jump
// is told as it is in an ordinary function: once, however many copies of the
// arm the expansion makes for the alternatives of its pattern.

struct D { D(int); ~D(); int v; };

#ifndef VALID_ONLY
template <class T> int into_an_arm(T k) {
  if (k == 9) goto inside; // expected-error {{cannot jump from this goto statement to its label}}
  match (k) {
    case (1 or 2) => { inside: ; } // expected-note {{jump enters a match handler}}
    case _ => ;
  }
  return 0;
}

template <class T> int over_a_variable(T k) {
  match (k) {
    case (1 or 2) => { goto l; D d(1); l: ; } // expected-error 2{{cannot jump from this goto statement to its label}} \
                                              // expected-note 2{{jump bypasses variable initialization}}
    case _ => ;
  }
  return 0;
}
int a = over_a_variable(1); // expected-note {{in instantiation of function template specialization 'over_a_variable<int>' requested here}}

template <class T> int between_arms(T k) {
  match (k) {
    case 1 => { goto other; } // expected-error 2{{cannot jump from this goto statement to its label}}
    case _ => { other: ; } // expected-note 2{{jump enters a match handler}}
  }
  return 0;
}
int b = between_arms(1); // expected-note {{in instantiation of function template specialization 'between_arms<int>' requested here}}

template <class T> int indirect(T k) {
  void *p = &&x;
  match (k) {
    case (1 or 2) => { D d(3); goto *p; } // expected-error 2{{cannot jump from this indirect goto statement to one of its possible targets}} \
                                          // expected-note 2{{jump exits scope of variable with non-trivial destructor}}
    case _ => ;
  }
x: // expected-note 2{{possible target of indirect goto statement}}
  return 0;
}
int c = indirect(1); // expected-note {{in instantiation of function template specialization 'indirect<int>' requested here}}
#endif

template <class T> int in_a_guard(T k) {
  match (k) { case int q if (({ if (q) goto out; true; })) => ; case _ => ; }
  return 0;
out:
  return 1;
}
int d = in_a_guard(1);

template <class T> int discarded(T k) {
  match constexpr (sizeof(T)) { case 4 => goto four; case _ => goto other; }
four:
  return 0;
other:
  return 1;
}
int e = discarded(1) + discarded('a');

template <class T> int addresses(T k) {
  void *p = &&zero;
  match (k) { case (1 or 2) => { p = &&one; goto *p; } case _ => ; }
zero:
  return 0;
one:
  return 1;
}
int f = addresses(1);

template <class... Ts> int pack(Ts... ts) {
  return (... + [&] {
    match (ts) { case 1 => goto one; case _ => ; }
    return 0;
  one:
    return 1;
  }());
}
int g = pack(1, 2L, 'c');
