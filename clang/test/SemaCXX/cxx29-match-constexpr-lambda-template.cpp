// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// A constexpr match in a generic lambda of a template is transformed again once
// the lambda is instantiated, and until then every arm is kept: only the arm
// that the later transformation selects takes part in the deduction of the
// result type, so the types of the other arms do not matter.

struct Pair { int a; int b; };
struct Four { static constexpr int value = 4; };
struct Nine { static constexpr int value = 9; };

// ---- a subject that is not dependent ------------------------------------------

// The first arm is selected.
template <class T>
constexpr double first_arm(T) {
  constexpr Pair v{0, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 5] => 2.5; case _ => 1; };
  };
  return l(0);
}
static_assert(first_arm(1) == 2.5);

// A later arm is selected.
template <class T>
constexpr double later_arm(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 0] => a; case _ => 1.5; };
  };
  return l(0);
}
static_assert(later_arm(1) == 1.5);

// The default arm is selected, after arms of two other types.
template <class T>
constexpr double default_arm(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) {
      case [int a, 0] => a;
      case [0, int b] => 'x';
      case _ => 1.5;
    };
  };
  return l(0);
}
static_assert(default_arm(1) == 1.5);

// The arm that is selected binds a variable of its pattern.
template <class T>
constexpr double binding_arm(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 0] => 'x'; case [4, int b] => b * 0.5; case _ => 7; };
  };
  return l(0);
}
static_assert(binding_arm(1) == 2.5);

// All the arms have the same type.
template <class T>
constexpr int same_type(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 0] => a; case [4, int b] => b; case _ => 1; };
  };
  return l(0);
}
static_assert(same_type(1) == 5);

// The result type is written.
template <class T>
constexpr double written_type(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) -> double { case [int a, 0] => a; case _ => 1.5; };
  };
  return l(0);
}
static_assert(written_type(1) == 1.5);

// ---- an arm that is not selected is not instantiated ---------------------------

template <class T>
constexpr int discarded_later(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 0] => T::missing; case _ => 1; };
  };
  return l(0);
}
static_assert(discarded_later(1) == 1);

template <class T>
constexpr int discarded_after(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [4, int b] => b; case [int a, int b] => T::missing; };
  };
  return l(0);
}
static_assert(discarded_after(1) == 5);

enum class Kind { A, B };
template <class T> struct Traits { static constexpr Kind kind = Kind::B; };

template <class T>
constexpr int by_kind(T) {
  auto l = [](auto) {
    return match constexpr (Traits<T>::kind) { case Kind::A => T::missing; case Kind::B => 2; };
  };
  return l(0);
}
static_assert(by_kind(1) == 2);

// The arms are statements, and return values of different types.
template <class T>
constexpr double statement_arms(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    match constexpr (v) {
      case [int a, 0] => { return a; }
      case _ => { return 1.5; }
    }
  };
  return l(0);
}
static_assert(statement_arms(1) == 1.5);

// ---- a subject whose type is dependent -----------------------------------------

// The type of the subject is a template parameter of the function.
template <class T>
constexpr double dependent_subject(T) {
  constexpr T v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 0] => a; case _ => 1.5; };
  };
  return l(0);
}
static_assert(dependent_subject(Pair{}) == 1.5);

template <class T>
constexpr double dependent_subject_first(T) {
  constexpr T v{4, 0};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 0] => a; case _ => 1.5; };
  };
  return l(0);
}
static_assert(dependent_subject_first(Pair{}) == 4);

// The type of the subject is that of a parameter of the lambda, which is still
// dependent when the function is instantiated.
template <class T>
constexpr double lambda_subject(T) {
  auto l = [](auto x) {
    constexpr decltype(x) v{4, 5};
    return match constexpr (v) { case [int a, 0] => a; case _ => 1.5; };
  };
  return l(Pair{});
}
static_assert(lambda_subject(1) == 1.5);

// Each specialization of the lambda selects its own arm.
struct A { static constexpr Pair value{4, 0}; };
struct B { static constexpr Pair value{7, 7}; };
struct C { static constexpr Pair value{1, 1}; };
template <class T>
constexpr double three_subjects(T) {
  auto l = [](auto tag) {
    constexpr Pair v = decltype(tag)::value;
    return match constexpr (v) { case [int a, 0] => a; case [7, 7] => 'x'; case _ => 1.5; };
  };
  return l(A{}) + l(B{}) + l(C{});
}
static_assert(three_subjects(1) == 4 + 'x' + 1.5);

// ---- a non-type template parameter as the subject ------------------------------

template <Pair P>
constexpr double nttp_subject() {
  auto l = [](auto) {
    return match constexpr (P) { case [int a, 0] => a; case _ => 1.5; };
  };
  return l(0);
}
static_assert(nttp_subject<Pair{4, 5}>() == 1.5);
static_assert(nttp_subject<Pair{4, 0}>() == 4);

// ---- a lambda that captures this, in a member of a class template --------------

template <class T>
struct Holder {
  static constexpr Pair v{4, 5};
  constexpr double later() const {
    auto l = [this](auto) {
      return match constexpr (v) { case [int a, 0] => a; case _ => 1.5; };
    };
    return l(0);
  }
  constexpr double first() const {
    auto l = [this](auto) {
      return match constexpr (v) { case [4, int b] => 'x'; case _ => 1.5; };
    };
    return l(0);
  }
};
static_assert(Holder<int>{}.later() == 1.5);
static_assert(Holder<int>{}.first() == 'x');

// ---- a member template of a class template, whose subject stays dependent ------

template <class T>
struct Outer {
  template <class U>
  constexpr double member() const {
    constexpr U u{4, 5};
    return match constexpr (u) { case [int a, 0] => a; case _ => 1.5; };
  }
  template <class U>
  constexpr double member_first() const {
    constexpr U u{4, 0};
    return match constexpr (u) { case [int a, 0] => a; case _ => 1.5; };
  }
  template <class U>
  constexpr double member_lambda() const {
    auto l = [](auto) {
      constexpr U u{4, 5};
      return match constexpr (u) { case [int a, 0] => a; case _ => 1.5; };
    };
    return l(0);
  }
};
static_assert(Outer<int>{}.member<Pair>() == 1.5);
static_assert(Outer<int>{}.member_first<Pair>() == 4);
static_assert(Outer<int>{}.member_lambda<Pair>() == 1.5);

// ---- a lambda in a lambda ------------------------------------------------------

template <class T>
constexpr double nested(T) {
  constexpr Pair v{4, 5};
  auto outer = [&](auto) {
    auto inner = [&](auto) {
      return match constexpr (v) { case [int a, 0] => a; case _ => 1.5; };
    };
    return inner(0);
  };
  return outer(0);
}
static_assert(nested(1) == 1.5);

// ---- an arm that cannot be decided yet -----------------------------------------

// A pattern that depends on a parameter of the lambda is decided by the call.
template <class T>
constexpr double undecided(T) {
  constexpr Pair v{4, 0};
  auto l = [&](auto tag) {
    return match constexpr (v) { case [decltype(tag)::value, 0] => 'x'; case _ => 1.5; };
  };
  return l(Four{}) + l(Nine{});
}
static_assert(undecided(1) == 'x' + 1.5);

// ---- the result type and the bindings name the template parameter --------------

template <class T>
constexpr T written_dependent(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) -> T { case [int a, 0] => 'x'; case _ => 3; };
  };
  return l(0);
}
static_assert(written_dependent(1.0) == 3.0);
static_assert(written_dependent(1) == 3);

template <class T>
constexpr T typed_binding(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [T a, 0] => a; case [T a, T b] => b; };
  };
  return l(0);
}
static_assert(typed_binding(1) == 5);
