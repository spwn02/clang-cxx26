// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// expected-no-diagnostics

// The arguments of the two calls are the same ones, and are not those of the
// same call: these are two templates.
struct Tag {};
constexpr Tag g(Tag, Tag) { return {}; }
constexpr char g(Tag, Tag, Tag) { return 0; }
constexpr int g(Tag, char) { return 0; }
constexpr int g(Tag, Tag, char, Tag) { return 1; }
template <class T> constexpr int k(T t, decltype(g(t, g(t, t), t)) * = nullptr) { return 1; }
template <class T> constexpr int k(T t, decltype(g(t, g(t, t, t))) * = nullptr) { return 2; }
constexpr int (*p)(Tag, char *) = k<Tag>;
constexpr int (*q)(Tag, int *) = k<Tag>;
static_assert(p(Tag{}, nullptr) == 1 && q(Tag{}, nullptr) == 2);
