// RUN: %clang_cc1 -std=c++29 -fsyntax-only -Wno-deprecated-volatile -verify %s

// An arm after an arm that applies to a subject of any type is not useful for
// any specialization of a template, and is diagnosed where it is written when
// the type of the subject depends on a template parameter (what the
// specializations do with an arm that is useful for some of them and not for
// others is the instantiation's: that arm "may be useful"). An arm that is
// guarded does not apply to every subject.
template <class T> int wildcard_first(T t) {
  return match (t) -> int {
    case _ => 1;
    case 2 => 3; // expected-error {{match case is redundant}}
  };
}

template <class T> int placeholder_first(T t) {
  return match (t) -> int {
    case auto x => 1;
    case 2 => 3; // expected-error {{match case is redundant}}
    case _ => 4; // expected-error {{match case is redundant}}
  };
}

template <class T> int reference_placeholder_first(T t) {
  return match (t) -> int {
    case const auto &x => 1;
    case 2 => 3; // expected-error {{match case is redundant}}
  };
}

template <class T> int lvalue_placeholder_first(T t) {
  return match (t) -> int {
    case auto &x => 1;
    case 2 => 3; // expected-error {{match case is redundant}}
  };
}

// `auto &x` does not apply to an rvalue, `const auto &x` not to a volatile one:
// the arm after it can be useful when the subject may be an rvalue.
template <class T> T make();
template <class T> int placeholder_and_rvalue(T t) {
  return match (make<T>()) -> int { case auto &x => 1; case 2 => 3; case _ => 4; }
       + match (static_cast<T &&>(t)) -> int { case const auto &x => 1; case _ => 3; };
}
int use_placeholder_and_rvalue =
    placeholder_and_rvalue<int &>(*new int) + placeholder_and_rvalue<volatile int>(1);

template <class T> constexpr int constexpr_match(T t) {
  return match constexpr (t) -> int {
    case _ => 1;
    case 2 => 3; // expected-error {{match case is redundant}}
  };
}

// The instantiations tell nothing more: the arm is told where it is written.
int use_wildcard_first = wildcard_first(4) + wildcard_first('c');

int generic_lambda() {
  auto l = [](auto t) {
    return match (t) -> int {
      case _ => 1;
      case 2 => 3; // expected-error {{match case is redundant}}
    };
  };
  return l(1) + l(2.0);
}

// Not irrefutable for every subject: guarded, a type that the subject may not
// have, a constrained placeholder, a decomposition.
template <class T> int guarded_first(T t) {
  return match (t) -> int {
    case auto x if (x > 0) => 1;
    case 2 => 3;
    case _ => 4;
  };
}

template <class T> int typed_first(T t) {
  return match (t) -> int {
    case int x => 1;
    case 2L => 3;
    case _ => 4;
  };
}

template <class T> int decomposition_first(T t) {
  return match (t) -> int {
    case auto [a, b] => 1;
    case 2 => 3;
    case _ => 4;
  };
}

template <class T> concept Integral = __is_integral(T);

template <class T> int constrained_first(T t) {
  return match (t) -> int {
    case Integral auto x => 1;
    case _ => 4;
  };
}
