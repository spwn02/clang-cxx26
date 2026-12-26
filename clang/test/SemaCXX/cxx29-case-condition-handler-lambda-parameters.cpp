// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// expected-no-diagnostics

// P2688R6 [stmt.pre]: a case condition whose pattern selects between
// alternatives (an or-pattern with bindings, a braced alternative, a pack of an
// inferred arity) is expanded into one condition for each candidate, and the
// handler is transformed once for each of them. A lambda in the handler is
// transformed with it: its parameters are rebuilt, and the body of the new
// lambda has to refer to the new parameters (it referred to those of the lambda
// that was written, "variable 'k' cannot be implicitly captured").

struct P { int a, b; };
struct T3 { int a, b, c; };

// ---- a lambda with parameters in the handler of an if ------------------------

constexpr int plain_parameter(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](int k) { return k + 1; };
    return g(2) + v;
  }
  return -1;
}
static_assert(plain_parameter({0, 5}) == 8);
static_assert(plain_parameter({5, 0}) == 8);
static_assert(plain_parameter({1, 1}) == -1);

constexpr int several_parameters(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](int k, int m, int n = 100) { return k * 10 + m + n; };
    return g(2, 3) + v;
  }
  return -1;
}
static_assert(several_parameters({0, 5}) == 128);
static_assert(several_parameters({5, 0}) == 128);

constexpr int default_argument_uses_binding(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [&](int k, int m = 7) { return k + m + v; };
    return g(1);
  }
  return -1;
}
static_assert(default_argument_uses_binding({0, 5}) == 13);
static_assert(default_argument_uses_binding({5, 0}) == 13);

// ---- captures ----------------------------------------------------------------

constexpr int captures(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int local = 100;
    auto by_copy = [v](int k) { return k + v; };
    auto by_reference = [&v](int k) { return k * v; };
    auto by_default = [=](int k) { return k + v + local; };
    auto by_init = [w = v + 1](int k) { return k + w; };
    return by_copy(1) + by_reference(2) * 100 + by_default(3) * 10000 +
           by_init(4) * 1000000;
  }
  return -1;
}
static_assert(captures({0, 5}) == 10 * 1000000 + 108 * 10000 + 10 * 100 + 6);
static_assert(captures({5, 0}) == 10 * 1000000 + 108 * 10000 + 10 * 100 + 6);

// A parameter that has the name of the binding hides it.
constexpr int parameter_hides_binding(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](int v) { return v + 1; };
    return g(20) * 100 + v;
  }
  return -1;
}
static_assert(parameter_hides_binding({0, 5}) == 2105);
static_assert(parameter_hides_binding({5, 0}) == 2105);

// ---- generic and nested lambdas ----------------------------------------------

constexpr int generic_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](auto k, auto m) { return k + m; };
    return g(2, 3) * 100 + g(1.5, 0.5) * 10 + v;
  }
  return -1;
}
static_assert(generic_lambda({0, 5}) == 525);
static_assert(generic_lambda({5, 0}) == 525);

constexpr int parameter_pack(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](auto... ks) { return (ks + ... + 0); };
    return g(1, 2, 3) * 10 + v;
  }
  return -1;
}
static_assert(parameter_pack({0, 5}) == 65);
static_assert(parameter_pack({5, 0}) == 65);

constexpr int nested_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](int k) { return [k](int j) { return [&](int i) { return k * 100 + j * 10 + i; }(3); }(2); };
    return g(1) * 10 + v;
  }
  return -1;
}
static_assert(nested_lambda({0, 5}) == 1235);
static_assert(nested_lambda({5, 0}) == 1235);

constexpr int trailing_type_uses_parameter(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](int k) -> decltype(k) { return k + 1; };
    auto h = [](long k) noexcept(noexcept(k + 1)) { return k + 1; };
    static_assert(noexcept(h(1)));
    return g(2) * 10 + int(h(3)) + v;
  }
  return -1;
}
static_assert(trailing_type_uses_parameter({0, 5}) == 39);
static_assert(trailing_type_uses_parameter({5, 0}) == 39);

// ---- in the other statements and in a match --------------------------------

constexpr int in_while(P p) {
  int n = 0;
  while (case [0, int v] or [int v, 0] = p) {
    auto g = [](int k) { return k * 2; };
    n = g(v) + 1;
    break;
  }
  return n;
}
static_assert(in_while({0, 5}) == 11);
static_assert(in_while({5, 0}) == 11);
static_assert(in_while({1, 1}) == 0);

constexpr int in_for(P p) {
  int n = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    auto g = [](int k) { return k + 1; };
    n = g(v) + i;
    break;
  }
  return n;
}
static_assert(in_for({0, 5}) == 6);
static_assert(in_for({5, 0}) == 6);

constexpr int in_match_arm(P p) {
  return match (p) {
    case [0, int v] or [int v, 0] => [](int k) { return k + 1; }(2) + v;
    case _ => -1;
  };
}
static_assert(in_match_arm({0, 5}) == 8);
static_assert(in_match_arm({5, 0}) == 8);
static_assert(in_match_arm({1, 1}) == -1);

constexpr int in_match_arm_statement(P p) {
  match (p) {
    case [0, int v] or [int v, 0] => {
      auto g = [](int k) { return k + 1; };
      return g(2) + v;
    }
    case _ => return -1;
  }
}
static_assert(in_match_arm_statement({0, 5}) == 8);
static_assert(in_match_arm_statement({5, 0}) == 8);
static_assert(in_match_arm_statement({1, 1}) == -1);

// A pack of an inferred arity.
constexpr int in_pack(T3 t) {
  if (case [auto... xs] = t) {
    auto g = [](int k) { return k + 1; };
    return g(2) * 100 + (xs + ...);
  }
  return -1;
}
static_assert(in_pack({1, 2, 3}) == 306);

// A case condition in the lambda, in the handler.
constexpr int condition_in_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](P r, int k) {
      if (case [1, int w] or [int w, 1] = r)
        return w + k;
      return -2;
    };
    return g(q, 100) + v;
  }
  return -1;
}
static_assert(condition_in_lambda({0, 5}, {1, 4}) == 109);
static_assert(condition_in_lambda({5, 0}, {4, 1}) == 109);
static_assert(condition_in_lambda({5, 0}, {4, 5}) == 3);
