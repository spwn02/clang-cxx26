// RUN: %check_clang_tidy %s bugprone-standalone-empty %t

// The class of the argument of a non-member 'empty' need not have a definition:
// the call binds a reference, so a specialization of a class template that
// nothing else needed is never instantiated, and a class can be declared only.
// The check looks for a 'clear' in a class that has a definition, and reports
// the result of 'empty' otherwise.

namespace std {

template <typename T>
struct vector_with_clear {
  bool empty() const;
  void clear();
};

struct with_clear {
  bool empty();
  void clear();
};

struct declared_only;

template <typename T>
bool empty(T &&);

} // namespace std

void test_not_instantiated(std::vector_with_clear<int> &v) {
  std::empty(v);
  // CHECK-MESSAGES: :[[#@LINE-1]]:3: warning: ignoring the result of 'std::empty' [bugprone-standalone-empty]
}

void test_declared_only(std::declared_only &d) {
  std::empty(d);
  // CHECK-MESSAGES: :[[#@LINE-1]]:3: warning: ignoring the result of 'std::empty' [bugprone-standalone-empty]
}

void test_instantiated(std::vector_with_clear<char> &v) {
  using Empty = decltype(v.empty());
  std::empty(v);
  // CHECK-MESSAGES: :[[#@LINE-1]]:3: warning: ignoring the result of 'std::empty'; did you mean 'clear()'? [bugprone-standalone-empty]
  // CHECK-FIXES: v.clear();
}

void test_defined(std::with_clear &c) {
  std::empty(c);
  // CHECK-MESSAGES: :[[#@LINE-1]]:3: warning: ignoring the result of 'std::empty'; did you mean 'clear()'? [bugprone-standalone-empty]
  // CHECK-FIXES: c.clear();
}
