// RUN: %check_clang_tidy %s bugprone-standalone-empty %t -- -- -target x86_64-pc-windows-msvc -fms-extensions

namespace std {
template <typename T>
struct vector {
  bool empty();
};
} // namespace std

// The filter expression of an `__except` handler is a used value.
void seh_filter() {
  std::vector<int> vec;
  __try {
  } __except (vec.empty()) {
  }
}

void discarded() {
  std::vector<int> vec;
  vec.empty();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
}
