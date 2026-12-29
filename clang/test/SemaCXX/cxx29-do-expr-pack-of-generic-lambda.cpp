// RUN: %clang_cc1 -std=c++29 -verify %s

// The body of a do-expression names a pack that the generic lambda around it
// declares: an expansion in the lambda that encloses the do-expression expands
// it, as it does in a function template.

template <class... A> constexpr int sum(A... a) { return (0 + ... + a); }

constexpr int fold() {
  int s = 0;
  auto in = [&](auto... u) {
    ((s += do -> int { (void)u; do_return (int)u * 2; }), ...);
  };
  in(1, 2L, 3);
  return s;
}
static_assert(fold() == 12);

static_assert([](auto... u) {
  return sum(do -> int { int v = u; v *= 10; do_return v; }...);
}(1, 2L, 3) == 60);

static_assert([](auto... u) {
  return sum(do -> int { do_return do -> int { do_return u + 1; } * 2; }...);
}(1, 2, 3) == 18);

static_assert([](auto... u) {
  return sum(do -> int { do_return [=] { return u; }(); }...);
}(1, 2, 3) == 6);

static_assert([](auto... u) {
  return sum(do -> int { do_return u * sum(u...); }...);
}(1, 2, 3) == 36);

static_assert([]<class... U>(U... u) {
  return sum(do -> int { U z = u; do_return z + sizeof(U); }...);
}(1, 2L) == 3 + sizeof(int) + sizeof(long));

template <class... T> constexpr int nested(T... t) {
  return [](auto... u) {
    return [=](auto... w) { return sum(do -> int { do_return u * w; }...); }
        (4, 5, 6);
  }(t...);
}
static_assert(nested(1, 2, 3) == 32);

static_assert([](auto... u)
                requires(do -> bool { do_return sizeof(u) == sizeof(int); } &&
                         ...)
              { return 1; }(1, 2) == 1);

// Statements and declarations in the body.
static_assert([](auto... u) {
  return sum(do -> int {
    struct L { decltype(u) a; };
    static_assert(sizeof(u) >= 4);
    if constexpr (sizeof(u) == sizeof(int))
      do_return L{u}.a;
    else
      do_return 10 * (int)L{u}.a;
  }...);
}(1, 3L) == (sizeof(long) == sizeof(int) ? 4 : 31));
static_assert([](auto... u) {
  return sum(do -> int {
    template for (auto x : {1, 2})
      { if (x == u) do_return 7; }
    do_return 0;
  }...);
}(1, 3) == 7);

// Nothing expands these.
auto e1 = [](auto... u) {
  return do -> int { do_return u; }; // expected-error {{expression contains unexpanded parameter pack 'u'}}
};
auto e2 = [](auto... u) {
  int x = do -> int { do_return u; }; // expected-error {{initializer contains unexpanded parameter pack 'u'}}
  return x;
};
auto e3 = [](auto... u) {
  if (do -> bool { do_return u; }) // expected-error {{expression contains unexpanded parameter pack 'u'}}
    return 1;
  return 0;
};
auto e4 = [](auto... u) {
  return [=] { return do -> int { do_return u; }; }(); // expected-error {{expression contains unexpanded parameter pack 'u'}}
};
