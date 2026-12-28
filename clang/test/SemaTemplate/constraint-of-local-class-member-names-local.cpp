// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The constraint of a member function of a local class is not substituted with
// the class: it names what the function around the class declared when it was
// parsed. The iterations of an expansion statement, and the blocks of a
// function, declare a name more than once, and the constraint was checked with
// one of the declarations for all of them (or the result for the first one was
// taken for the others).

namespace iteration {
constexpr int h() { int s = 0; template for (constexpr int i : {1, 2}) { struct M { constexpr int g() const requires (i == 1) { return 1; } constexpr int g() const { return 10; } }; s += M{}.g(); } return s; }
static_assert(h() == 11);
}

namespace iteration_in_template {
template <class T> constexpr int h() { int s = 0; template for (constexpr int i : {1, 2}) { struct M { constexpr int g() const requires (sizeof(T) == 4 && i == 1) { return 1; } constexpr int g() const { return 10; } }; s += M{}.g(); } return s; }
static_assert(h<int>() == 11);
static_assert(h<char>() == 20);
}

namespace constant_of_template {
template <class T> constexpr int h() { constexpr int i = sizeof(T); struct M { constexpr int g() const requires (i == 1) { return 1; } constexpr int g() const { return 10; } }; return M{}.g(); }
static_assert(h<char>() == 1);
static_assert(h<int>() == 10);
}

namespace alias_of_iteration {
template <class T> constexpr int h() { int s = 0; template for (constexpr int i : {1, 2}) { using X = char[i]; struct M { constexpr int g() const requires (sizeof(X) == 1) { return 1; } constexpr int g() const { return 10; } }; s += M{}.g(); } return s; }
static_assert(h<int>() == 11);
}

namespace blocks {
template <class T> constexpr int h() {
  int s = 0;
  { constexpr int i = 1; struct M { constexpr int g() const requires (i == 1 && sizeof(T) == 4) { return 1; } constexpr int g() const { return 10; } }; s += M{}.g(); }
  { constexpr int i = 2; struct M { constexpr int g() const requires (i == 1 && sizeof(T) == 4) { return 1; } constexpr int g() const { return 10; } }; s += M{}.g(); }
  { using i = T; struct M { constexpr int g() const requires (sizeof(i) == 4) { return 1; } constexpr int g() const { return 10; } }; s += 10 * M{}.g(); }
  { using i = char; struct M { constexpr int g() const requires (sizeof(i) == 4) { return 1; } constexpr int g() const { return 10; } }; s += 10 * M{}.g(); }
  return s;
}
static_assert(h<int>() == 121);
}

namespace nested_requirement_in_iteration {
constexpr int h() { int s = 0; template for (constexpr int i : {1, 2}) { s += [](auto x) { if constexpr (requires { requires i == 1; }) return 1; else return 10; }(1); s += 100 * [](auto x) { if constexpr (requires { requires i == sizeof(x); }) return 1; else return 10; }(char()); } return s; }
static_assert(h() == 1111);
}
