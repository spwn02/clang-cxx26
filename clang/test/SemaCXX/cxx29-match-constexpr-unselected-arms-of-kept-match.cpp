// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The arms of a `match constexpr` that is not selected are not instantiated:
// in the body of a generic lambda of a function template the match is kept for
// the instantiation of the lambda, which has the subject of the arms. When the
// subject does not depend on the lambda, the arm that is selected is known
// when the template is instantiated, also when the patterns have an or-pattern
// that declares variables (its alternative is chosen for the subject) or a
// pack (its elements are the subject's), and the code of the arms that are not
// selected (`T::missing` for a type that has no such member) is not
// instantiated. The values are computed by hand.
struct P { int a, b; };
struct NM {};

// The first alternative `[0, int a]` binds a = 1 for P{0, 1}.
template <class T> constexpr int first_alternative() {
  auto l = [](auto) {
    return match constexpr (P{0, 1}) -> int {
      case [0, int a] or [int a, 0] => a;
      case _ => T::missing;
    };
  };
  return l(0);
}
static_assert(first_alternative<NM>() == 1);

// The second alternative `[int a, 0]` binds a = 2 for P{2, 0}.
template <class T> constexpr int second_alternative() {
  auto l = [](auto) {
    return match constexpr (P{2, 0}) -> int {
      case [0, int a] or [int a, 0] => a;
      case _ => T::missing;
    };
  };
  return l(0);
}
static_assert(second_alternative<NM>() == 2);

// No alternative applies to P{3, 1}: the first arm is not selected, the second is.
template <class T> constexpr int arm_not_selected() {
  auto l = [](auto) {
    return match constexpr (P{3, 1}) -> int {
      case [0, int a] or [int a, 0] => T::missing;
      case _ => 9;
    };
  };
  return l(0);
}
static_assert(arm_not_selected<NM>() == 9);

// A pack: the two elements of P{0, 1} are 0 and 1.
template <class T> constexpr int pack_selected() {
  auto l = [](auto) {
    return match constexpr (P{0, 1}) -> int {
      case [auto... xs] if (sizeof...(xs) == 2) => (xs + ... + 0);
      case _ => T::missing;
    };
  };
  return l(0);
}
static_assert(pack_selected<NM>() == 1);

template <class T> constexpr int pack_arm_not_selected() {
  auto l = [](auto) {
    return match constexpr (P{0, 1}) -> int {
      case [auto... xs] if (sizeof...(xs) == 3) => T::missing;
      case _ => 5;
    };
  };
  return l(0);
}
static_assert(pack_arm_not_selected<NM>() == 5);

// A guard or a handler that depends on the parameter of the lambda is left to
// the instantiation of the lambda, which selects the arm for its argument: the
// arm that is selected here is the one for which what is known here holds, and
// the arms before it that do not apply are not instantiated either. With
// sizeof(w) == 4 for an int and 1 for a char.
template <class T> constexpr int guard_depends_on_lambda(auto x) {
  auto l = [](auto w) {
    return match constexpr (P{0, 1}) -> int {
      case [0, int a] or [int a, 0] if (sizeof(w) == 4) => a;
      case _ => 100;
    };
  };
  return l(x);
}
static_assert(guard_depends_on_lambda<int>(0) == 1);
static_assert(guard_depends_on_lambda<int>('c') == 100);

template <class T> constexpr int handler_depends_on_lambda(auto x) {
  auto l = [](auto w) {
    return match constexpr (P{3, 3}) -> int {
      case [0, int a] or [int a, 0] => T::missing;
      case [auto... xs] if (sizeof...(xs) == 2) => (xs + ... + (int)sizeof(w));
      case _ => T::missing;
    };
  };
  return l(x);
}
static_assert(handler_depends_on_lambda<NM>(0) == 10);
static_assert(handler_depends_on_lambda<NM>('c') == 7);

// The arm that is selected is instantiated, and what it gets wrong is an error.
template <class T> constexpr int selected_arm_is_wrong() {
  auto l = [](auto) { // expected-note {{while substituting into a lambda expression here}}
    return match constexpr (P{0, 1}) -> int {
      case [0, int a] or [int a, 0] => T::missing; // expected-error {{no member named 'missing' in 'NM'}}
      case _ => 1;
    };
  };
  return l(0);
}
int use = selected_arm_is_wrong<NM>(); // expected-note {{in instantiation of function template specialization 'selected_arm_is_wrong<NM>' requested here}}

// Which arm is selected is found out before the arms are made, and an error in
// a template that the guard, or a pattern, of an arm instantiates is told
// then: nothing instantiates it again, and the program was accepted.
namespace errors_in_what_a_guard_instantiates {
struct Pair {
  int a, b;
};
template <class U> struct Member {
  typename U::nope x; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}}
  static constexpr bool v = true;
};
template <class T> int member(T t) {
  auto l = [&](auto w) { // expected-note 1+{{while substituting into a lambda expression here}}
    return match constexpr (Pair{0, 3}) -> int {
      case [int x, 0] or [0, int x] if (Member<T>::v) => 1; // expected-note {{in instantiation of template class}}
      case _ => 2;
    };
  };
  return l(1);
}
int use_member = member(1); // expected-note 1+{{in instantiation of function template specialization}}

template <class U> constexpr auto body(U u) { // expected-note 0+{{candidate template ignored}}
  return u.nope; // expected-error {{member reference base type 'int' is not a structure or union}}
}
template <class T> int function(T t) {
  auto l = [&](auto w) { // expected-note 1+{{while substituting into a lambda expression here}}
    return match constexpr (Pair{0, 3}) -> int {
      case [int x, 0] or [0, int x] if (body(T{}) == 1) => 1; // expected-note {{in instantiation of function template specialization}} \
                                                                 expected-error 0+{{no matching function for call to 'body'}}
      case _ => 2;
    };
  };
  return l(1);
}
int use_function = function(1); // expected-note 1+{{in instantiation of function template specialization}}
} // namespace errors_in_what_a_guard_instantiates
