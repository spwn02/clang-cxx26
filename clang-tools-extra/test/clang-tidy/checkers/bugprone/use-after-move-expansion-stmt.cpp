// RUN: %check_clang_tidy -std=c++29 %s bugprone-use-after-move %t -- -- -fno-delayed-template-parsing

// The checks that start from a statement of the control flow graph and look for
// its ancestors need them for the code of the instantiations of an expansion
// statement ('template for'), which the graph has and the traversal of the
// syntax tree used not to reach: the matcher gave up with "Tried to match
// orphan node".

namespace std {
template <typename T> struct remove_reference { using type = T; };
template <typename T> struct remove_reference<T &> { using type = T; };
template <typename T> struct remove_reference<T &&> { using type = T; };
template <typename T>
constexpr typename remove_reference<T>::type &&move(T &&x) {
  return static_cast<typename remove_reference<T>::type &&>(x);
}
} // namespace std

struct A {
  A();
  A(A &&);
  void foo() const;
};
struct Pair {
  int a;
  int b;
};

void consume(A &&);

// The move in the init-statement happens before the first element.
void moved_in_init_statement() {
  A a;
  template for (A moved = std::move(a); auto v : {1, 2}) {
    (void)v;
    a.foo();
    // CHECK-NOTES: :[[@LINE-1]]:5: warning: 'a' used after it was moved [bugprone-use-after-move]
    // CHECK-NOTES: :[[@LINE-4]]:27: note: move occurred here
  }
}

// What the body does follows what comes before the statement.
void moved_before() {
  A a;
  consume(std::move(a));
  template for (auto v : {1, 2}) {
    (void)v;
    a.foo();
    // CHECK-NOTES: :[[@LINE-1]]:5: warning: 'a' used after it was moved [bugprone-use-after-move]
    // CHECK-NOTES: :[[@LINE-5]]:3: note: move occurred here
  }
}

// No use follows the move.
void not_used_after() {
  A a;
  template for (auto v : {1, 2}) {
    (void)v;
  }
  consume(std::move(a));
}

// The instantiations of a function template are analyzed as the ones of a
// function that is not a template.
template <class T>
void in_template(T t) {
  A a;
  template for (auto v : t) {
    (void)v;
  }
  consume(std::move(a));
  a.foo();
  // CHECK-NOTES: :[[@LINE-1]]:3: warning: 'a' used after it was moved [bugprone-use-after-move]
  // CHECK-NOTES: :[[@LINE-3]]:3: note: move occurred here
}
template void in_template<Pair>(Pair);
