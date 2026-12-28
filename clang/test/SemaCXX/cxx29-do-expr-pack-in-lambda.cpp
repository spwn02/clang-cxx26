// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A do-expression in a lambda that names a pack: the expansion that it is in
// can be in the lambda, and it can be around the lambda. The lambda was told
// that it has an unexpanded pack in both cases, and the first one asserted
// ("Unable to find unexpanded parameter packs").

template <class... T> constexpr int sum(T... x) { return (0 + ... + x); }
// the fold in the lambda expands the pack
template <int... Ns> constexpr int inside() {
  return [&] { return (0 + ... + (do -> int { bool k = Ns > 1; do_return k ? Ns : 0; })); }();
}
static_assert(inside<1, 2, 3>() == 5);
template <int... Ns> constexpr int inside_args() {
  return [] { return sum(do -> int { int k = Ns * 2; do_return k; }...); }();
}
static_assert(inside_args<1, 2, 3>() == 12);
// the expansion is around the lambda
template <int... Ns> constexpr int around() {
  return sum([] { return do -> int { int k = Ns * 2; do_return k; }; }()...);
}
static_assert(around<1, 2, 3>() == 12);
template <int... Ns> constexpr int around_statement() {
  return sum([] { int r = 0; (do { int k = Ns * 2; r = k; }); return r; }()...);
}
static_assert(around_statement<1, 2, 3>() == 12);
template <class... Ts> constexpr int around_type() {
  return sum([] { return do -> int { Ts k = 2; do_return (int)sizeof(k); }; }()...);
}
static_assert(around_type<char, int>() == 5);
template <class... Ts> constexpr int around_alias() {
  return sum([] { return do -> int { using X = Ts; do_return (int)sizeof(X); }; }()...);
}
static_assert(around_alias<char, int>() == 5);
template <int... Ns> constexpr int around_array() {
  return sum([] { return do -> int { int z[Ns]; do_return (int)(sizeof(z) / sizeof(int)); }; }()...);
}
static_assert(around_array<1, 2, 3>() == 6);
template <int... Ns> constexpr int around_align() {
  return sum([] { return do -> int { struct alignas(Ns) A {}; do_return (int)alignof(A); }; }()...);
}
static_assert(around_align<1, 2, 4>() == 7);
template <int... Ns> constexpr int around_align_only() {
  return sum([] { return do -> int { alignas(Ns) int z = 1; do_return z; }; }()...);
}
static_assert(around_align_only<4, 8>() == 2);
// both: one pack in the lambda, one around it
template <int... Ns> struct A { template <int... Ms> static constexpr int both() {
  return sum([] { return Ms * (0 + ... + (do -> int { int k = Ns; do_return k; })); }()...);
} };
static_assert(A<1, 2>::both<1, 10>() == 33);
template <int... Ns> constexpr int nested_do() {
  return [] { return do -> int { do_return (0 + ... + (do -> int { int k = Ns; do_return k; })); }; }();
}
static_assert(nested_do<1, 2, 3>() == 6);
template <int... Ns> constexpr int decl_in_lambda() {
  return sum([] { decltype(do -> int { int k = Ns; do_return k; }) z = Ns; return z; }()...);
}
static_assert(decl_in_lambda<1, 2, 3>() == 6);
template <int... Ns> constexpr int cond_in_lambda() {
  return sum([] { if (do -> bool { bool k = Ns > 1; do_return k; }) return 1; return 0; }()...);
}
static_assert(cond_in_lambda<1, 2, 3>() == 2);
template <int... Ns> constexpr int capture_in_lambda() {
  return sum([q = do -> int { int k = Ns; do_return k; }] { return q; }()...);
}
static_assert(capture_in_lambda<1, 2, 3>() == 6);
template <int... Ns> constexpr int inner_lambda() {
  return sum([] { return [] { return do -> int { int k = Ns; do_return k; }; }(); }()...);
}
static_assert(inner_lambda<1, 2, 3>() == 6);

// The same in the guard of an arm of a match.
template <int... Ns> constexpr int in_guard(int v) {
  return [&] {
    return (0 + ... + (match (v) -> int {
              case 1 if (do -> bool { bool k = Ns > 1; do_return k; }) => Ns;
              case _ => 0;
            }));
  }();
}
static_assert(in_guard<1, 2, 3>(1) == 5);
static_assert(in_guard<1, 2, 3>(2) == 0);

// Nothing expands it.
template <int... Ns> int in_lambda() {
  return [] { return do -> int { int k = Ns; do_return k; }; }(); // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <int... Ns> int in_lambda_discarded() {
  return [] { (do { int k = Ns; }); return 1; }(); // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <class... Ts> int in_lambda_type() {
  return [] { return do -> int { Ts k = 1; do_return 1; }; }(); // expected-error {{expression contains unexpanded parameter pack 'Ts'}}
}
template <int... Ns> int in_lambda_attribute() {
  return [] { return do -> int { alignas(Ns) int k = 1; do_return k; }; }(); // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
template <int... Ns> int lambda_in_do() {
  return do -> int { do_return [] { return Ns; }(); }; // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}
int pack_of_the_lambda() {
  return [](auto... x) { return do -> int { int k = x; do_return k; }; }(1); // expected-error {{initializer contains unexpanded parameter pack 'x'}}
}
