// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A pack that the pattern of a case condition or of a match arm declares has no
// expansion outside the code that the pattern governs: naming it without
// expanding it is diagnosed where it is named, in a function, in a template and
// in a lambda (the generic one included), not when the pack is substituted.

struct Pair { int a; int b; };

int if_plain(Pair w) {
  if (case [auto &&first, auto &&...rest] = w) { return rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ } else { return -1; }
}

int if_generic_lambda() {
  auto l = [](auto w) {
    if (case [auto &&first, auto &&...rest] = w) { return rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ } else { return -1; }
  };
  return 0;
}

int if_generic_lambda_called(Pair v) {
  auto l = [](auto w) {
    if (case [auto &&first, auto &&...rest] = w) { return rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ } else { return -1; }
  };
  return l(v);
}

template <class T>
int if_template_generic_lambda(T v) {
  auto l = [](auto w) {
    if (case [auto &&first, auto &&...rest] = w) { return rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ } else { return -1; }
  };
  return l(v);
}

template <class T>
int if_template_lambda(T v) {
  auto l = [](Pair w) {
    if (case [auto &&first, auto &&...rest] = w) { return rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ } else { return -1; }
  };
  return l(Pair{});
}

// The handler of an arm of a match is an expression: it is diagnosed too.
int match_plain(Pair w) {
  return match (w) { case [auto &&first, auto &&...rest] => rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ case _ => -1; };
}

template <class T>
int match_template(T w) {
  return match (w) { case [auto &&first, auto &&...rest] => rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ case _ => -1; };
}

int match_constexpr(Pair w) {
  return match constexpr (w) { case [auto &&first, auto &&...rest] => rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ case _ => -1; };
}

int match_generic_lambda() {
  auto l = [](auto w) {
    return match (w) { case [auto &&first, auto &&...rest] => rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ case _ => -1; };
  };
  return 0;
}

int match_not_return(Pair w) {
  return match (w) { case [auto &&first, auto &&...rest] => !return rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ case _ => -1; };
}

int match_decomposition(Pair w) {
  return match (w) { case auto [first, ...rest] => rest; /* expected-error {{expression contains unexpanded parameter pack 'rest'}} */ case _ => -1; };
}

// A handler that expands the pack is fine, and so is one that names a pack of
// an enclosing template for an expansion outside the match.
template <class... Ts>
int outer_pack(Ts... ts) { return (match (1) { case _ => ts; } + ... + 0); }

int expands(Pair w) {
  return match (w) { case [auto &&first, auto &&...rest] => (int)sizeof...(rest); case _ => -1; };
}

int use() { return outer_pack(1, 2) + expands(Pair{}); }
