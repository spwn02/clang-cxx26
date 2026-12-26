// RUN: not %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -o /dev/null %s 2>&1 | FileCheck %s

// A variable that the subject of a match names is used by the match, and a
// lambda that does not capture it says so, whatever the pattern of the arms is:
// the pattern of an arm that declares a pack can be skipped when the lambda is
// instantiated, but the use of the subject is not the pattern's to give up.

struct Agg2 { int x1; int x2; };
template <int N> constexpr auto make() { return Agg2{1, 2}; }

template <int N> struct H {
  int run() {
    constexpr auto s = make<N>();
    auto l = [this](auto) {
      return match (s) { case [4, auto &&...rest] => 1; case _ => -1; };
    };
    return l(0);
  }
};
int use() { return H<2>{}.run(); }

template <int N> int function_template() {
  constexpr auto s = make<N>();
  auto l = [](auto) { return match (s) { case [4, auto &&...rest] => 1; case _ => -1; }; };
  return l(0);
}
int use2() { return function_template<2>(); }

// A pattern without a pack gives the same error.
template <int N> int no_pack() {
  constexpr auto s = make<N>();
  auto l = [](auto) { return match (s) { case [4, auto &&r] => 1; case _ => -1; }; };
  return l(0);
}
int use3() { return no_pack<2>(); }

// A capture makes it fine.
template <int N> int captured() {
  constexpr auto s = make<N>();
  auto l = [&](auto) { return match (s) { case [1, auto &&...rest] => 1; case _ => -1; }; };
  return l(0);
}
int use4() { return captured<2>(); }

// CHECK: error: variable 's' cannot be implicitly captured in a lambda with no capture-default specified
// CHECK: in instantiation of function template specialization 'H<2>::run()::(lambda)::operator()<int>'
// CHECK: error: variable 's' cannot be implicitly captured in a lambda with no capture-default specified
// CHECK: in instantiation of function template specialization 'function_template()::(lambda)::operator()<int>'
// CHECK: error: variable 's' cannot be implicitly captured in a lambda with no capture-default specified
// CHECK: in instantiation of function template specialization 'no_pack()::(lambda)::operator()<int>'
// CHECK: 3 errors generated.
