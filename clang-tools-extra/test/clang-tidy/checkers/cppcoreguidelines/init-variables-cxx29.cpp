// RUN: %check_clang_tidy -std=c++29 %s cppcoreguidelines-init-variables %t

// A variable that a pattern declares is bound by the match, never by an
// initializer written next to it: no warning, and no fix-it that would make the
// pattern ill-formed.

using u32 = unsigned;

namespace std {
template <class T> struct alternative_traits;
struct alternative_info {
  decltype(^^int) info;
  bool empty = false;
  consteval alternative_info(decltype(^^int) value, bool empty = false)
      : info(value), empty(empty) {}
};
} // namespace std

inline constexpr int none_marker = 0;

struct Result {
  unsigned state;
  u32 payload;
};

template <> struct std::alternative_traits<Result> {
  static constexpr std::alternative_info alternatives[] = {
      ^^u32, {^^none_marker, true}};
  static constexpr bool has_residual_states = false;
  static constexpr __SIZE_TYPE__ index(const Result &value) noexcept {
    return value.state;
  }
  template <__SIZE_TYPE__ I, class Self>
  static constexpr decltype(auto) get(Self &&value) {
    return (static_cast<Self &&>(value).payload);
  }
};

struct Pair {
  int first;
  int second;
};

int alternative_pattern(Result result) {
  return match (result) {
    case {u32 value} => static_cast<int>(value);
    case {} => 0;
  };
}

int or_pattern(Pair pair) {
  return match (pair) {
    case [0, int value] or [int value, 0] => value;
    case [int left, int right] => left + right;
  };
}

int if_case(Pair pair) {
  if (case [0, int value] or [int value, 0] = pair)
    return value;
  return -1;
}

int decomposition_pattern(Pair pair) {
  return match (pair) {
    case [int first, int second] => first + second;
  };
}

int guarded_pattern(Result result) {
  return match (result) {
    case {u32 value} if (value > 0u) => static_cast<int>(value);
    case _ => 0;
  };
}

int in_a_lambda(Result result) {
  auto read = [](Result inner) {
    return match (inner) {
      case {u32 value} => static_cast<int>(value);
      case {} => 0;
    };
  };
  return read(result);
}

template <class T> int template_case(T subject) {
  return match (subject) {
    case {u32 value} => static_cast<int>(value);
    case {} => 0;
  };
}
template int template_case<Result>(Result);

template <class T> int template_or_pattern(T subject) {
  return match (subject) {
    case [0, auto value] or [auto value, 0] => value;
    case _ => -1;
  };
}
template int template_or_pattern<Pair>(Pair);

int ordinary_variable_in_a_handler(Result result) {
  int total = 0;
  match (result) {
    case {u32 value} => {
      int plain;
      // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: variable 'plain' is not initialized [cppcoreguidelines-init-variables]
      // CHECK-FIXES: int plain = 0;
      plain = static_cast<int>(value);
      total += plain;
    }
    case {} => ;
  }
  return total;
}
