// RUN: %clang_analyze_cc1 -std=c++2d \
// RUN:   -analyzer-checker=core,deadcode,alpha.deadcode.UnreachableCode \
// RUN:   -verify %s

// The arms of a match share the expressions that read the elements of the
// decomposition they bind. The analyzer merges two paths that reach the same
// statement in the same state, so it would follow only the first arm to get
// there and report the code of the others as never executed. Every arm that
// binds a pattern variable has to be explored: the checker reports no
// statement of these functions as unreachable.

// expected-no-diagnostics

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


int two_arms(Pair value) {
  return match (value) {
    case [0, int v] => v;
    case [int l, int r] => l + r;
  };
}

int three_arms(Pair value) {
  return match (value) {
    case [0, int v] => v;
    case [int l, 0] => l;
    case [int a, int b] => a - b;
  };
}

int arms_with_statements(Pair value) {
  int out = 0;
  match (value) {
    case [0, int v] => { out = v; out += 1; }
    case [int l, 0] => { out = l; out += 2; }
    case [int a, int b] => { out = a + b; out += 3; }
  }
  return out;
}

int arm_without_binding_between(Pair value) {
  return match (value) {
    case [0, int v] => v;
    case [1, 1] => 11;
    case [int l, int r] => l + r;
  };
}

int guarded(Pair value) {
  return match (value) {
    case [int l, int r] if (l < r) => r - l;
    case [int l, int r] if (l > r) => l - r;
    case _ => 0;
  };
}

int nested(Nested value) {
  return match (value) {
    case [[0 or 1, int left], int right] => left + right;
    case [[int a, int b], int c] => a + b + c;
  };
}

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

template <class T>
int templated(T value) {
  return match (value) {
    case [0, int v] => v;
    case [int l, int r] => l + r;
  };
}
template int templated<Pair>(Pair);

int pattern_declaration(int x) {
  return match (x) {
    case int value if (value < 0) => -value;
    case int value => value;
  };
}
