// RUN: %clang_analyze_cc1 -std=c++2d -analyzer-checker=core,deadcode -verify %s

// The variables that a pattern declares are initialized from the subject by
// the match (C++29, P2688): from the elements of a decomposition, from the
// alternative or the cast that the pattern selects. Those initializers read
// variables the compiler declares for the match (the decomposition, the
// projections). The analyzer has to see them declared, or it reads a variable
// that holds nothing and reports a null dereference or an undefined value at
// every use of a pattern variable. It also has to keep following every arm,
// although the arms read the elements of the decomposition through the same
// expressions.

struct Pair { int first; int second; };
struct Nested { Pair pair; int tail; };
struct Wrapper { int *pointer; int tag; };
struct Choice { unsigned state; int integer; long wide; };

namespace std {
template <class T> struct alternative_traits;
struct alternative_info {
  decltype(^^int) info;
  bool empty = false;
  consteval alternative_info(decltype(^^int) value, bool empty = false)
      : info(value), empty(empty) {}
};
} // namespace std

template <> struct std::alternative_traits<Choice> {
  static constexpr std::alternative_info alternatives[] = {^^int, ^^long};
  static constexpr bool has_residual_states = false;
  static constexpr __SIZE_TYPE__ index(const Choice &value) noexcept {
    return value.state;
  }
  template <__SIZE_TYPE__ I, class Self>
  static constexpr decltype(auto) get(Self &&value) {
    if constexpr (I == 0) {
      return (static_cast<Self &&>(value).integer);
    } else {
      return (static_cast<Self &&>(value).wide);
    }
  }
};

struct Shape { virtual ~Shape(); };
struct Circle : Shape { int radius; };
struct Triangle : Shape { int height; };

void sink(int);

// The variable that holds the subjects of a match with several is the
// compiler's: its initialization is not a dead store of the program.

int multiple_subjects(int a, int b) {
  return match (a, b) {
    case [1, 1] => 11;
    case [_, 2] => 2;
    case _ => 0;
  };
}

// A pattern variable that binds an element of a decomposition.

int decomposition(Pair value) {
  return match (value) {
    case [int first, int second] => first + second;
  };
}

int decomposition_one_element(Pair value) {
  return match (value) {
    case [int first, _] => first;
  };
}

int decomposition_in_if(Pair value) {
  if (case [0, int second] = value)
    return second;
  return 0;
}

// Each arm of a match that binds elements gets them from the same subject.

int two_arms_bind(Pair value) {
  return match (value) {
    case [0, int v] => v;
    case [int l, int r] => l + r;
  };
}

int three_arms_bind(Pair value) {
  return match (value) {
    case [0, int v] => v;
    case [int l, 0] => l;
    case [int a, int b] => a - b;
  };
}

// A binding used after the pattern matched: in the arm, in a later
// statement of the arm, and by the code that follows the match.

int binding_in_statement_arm(Pair value) {
  int out;
  match (value) {
    case [int first, int second] => {
      int sum = first + second;
      out = sum * 2;
    }
  }
  return out;
}

int binding_after_match(Pair value) {
  int out = 0;
  match (value) {
    case [0, int first] => out = first;
    case _ => out = -1;
  }
  return out;
}

// A guard reads the binding before the arm's body does.

int guarded(Pair value) {
  return match (value) {
    case [int l, int r] if (l < r) => r - l;
    case [int l, int r] if (l > r) => l - r;
    case _ => 0;
  };
}

int guarded_binding(int x) {
  return match (x) {
    case int value if (value < 0) => -value;
    case int value => value;
  };
}

// Nested patterns.

int nested(Nested value) {
  return match (value) {
    case [[0 or 1, int left], int right] => left + right;
    case [[int a, int b], int c] => a + b + c;
  };
}

int nested_pointer(Wrapper value) {
  return match (value) {
    case [int *pointer, int tag] => tag + (pointer != nullptr);
  };
}

// An or-pattern whose alternatives bind the same name.

int or_pattern(Pair value) {
  return match (value) {
    case [0, int v] or [int v, 0] => v;
    case _ => -1;
  };
}

int or_pattern_in_if(Pair value) {
  if (case [0, int v] or [int v, 0] = value)
    return v;
  return -1;
}

// The alternative that a pattern selects, and a pattern that casts.

int alternative(Choice value) {
  return match (value) {
    case { int bound } => bound;
    case { long bound } => static_cast<int>(bound);
  };
}

int cast(const Shape &shape) {
  return match (shape) {
    case const Circle &c => c.radius;
    case const Triangle &t => t.height;
    case _ => 0;
  };
}

// A pattern variable of a template, once instantiated.

template <class T>
int templated(T value) {
  return match (value) {
    case [0, int v] => v;
    case [int l, int r] => l + r;
  };
}
template int templated<Pair>(Pair);

// The patterns are not modeled, so an arm that binds a null pointer can be
// reached and the pointer is dereferenced: this is a real defect and it is
// still reported.

int null_binding(int tag) {
  Wrapper value = {nullptr, tag};
  return match (value) {
    case [int *pointer, int] => *pointer; // expected-warning {{Dereference of null pointer}}
  };
}

int null_binding_in_second_arm(int tag) {
  Wrapper value = {nullptr, tag};
  return match (value) {
    case [_, 0] => 0;
    case [int *pointer, int] => *pointer; // expected-warning {{Dereference of null pointer}}
  };
}

// The arms the bindings do not touch still report their own defects, and so
// do the arms that share the elements with an earlier arm.

int null_in_arm_without_binding(Pair value) {
  int *p = nullptr;
  return match (value) {
    case [0, 0] => *p; // expected-warning {{Dereference of null pointer}}
    case _ => 1;
  };
}

int null_in_arm_after_sharing(Pair value) {
  int *p = nullptr;
  return match (value) {
    case [0, int v] => v;
    case [int l, int r] => *p + l + r; // expected-warning {{Dereference of null pointer}}
  };
}

int null_in_arm_after_three(Pair value) {
  int *p = nullptr;
  return match (value) {
    case [0, int v] => v;
    case [int l, 0] => l;
    case [int a, int b] => *p + a + b; // expected-warning {{Dereference of null pointer}}
  };
}

int null_in_guard(Pair value) {
  int *p = nullptr;
  return match (value) {
    case [int l, int r] if (*p == l + r) => 1; // expected-warning {{Dereference of null pointer}}
    case _ => 0;
  };
}

int null_in_alternative(Choice value) {
  int *p = nullptr;
  return match (value) {
    case { int bound } => bound;
    case { long bound } => static_cast<int>(bound) + *p; // expected-warning {{Dereference of null pointer}}
  };
}

// A genuine defect in a pattern variable's own value is not hidden either.

int uninitialized_after_match(Pair value) {
  int out;
  match (value) {
    case [0, int first] => { if (first == 0) out = 1; }
    case _ => out = 2;
  }
  return out; // expected-warning {{Undefined or garbage value returned to caller}}
}

int divide_by_binding(Pair value) {
  return match (value) {
    case [0, int divisor] => 1 / divisor; // no warning: the divisor is unknown
    case _ => 0;
  };
}
