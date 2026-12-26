// RUN: %check_clang_tidy -std=c++29 %s bugprone-standalone-empty %t

// The rest of the condition of an if, while or for statement whose case
// condition selects between alternatives (an or-pattern) is in the
// instantiations of the case condition, and the statement holds the case
// condition alone: the result of an empty() in the rest of the condition is
// used, as it is in the plain form, where the rest is the right operand of an
// '&&'. An empty() whose result is not used in a handler or in the increment of
// a loop is ignored in both forms.

namespace std {
template <typename T>
struct vector {
  bool empty() const;
  void clear();
};

template <typename C>
bool empty(const C &);
} // namespace std

struct Pair {
  int first;
  int second;
};

void sink(int);
bool cnd();

void if_expanded(Pair p, std::vector<int> &w) {
  if (case [0, int a1] or [int a1, 0] = p and w.empty()) {
    sink(a1);
  }
}

void if_plain(Pair p, std::vector<int> &w) {
  if (case [0, int a2] = p and w.empty()) {
    sink(a2);
  }
}

void while_expanded(Pair p, std::vector<int> &w) {
  while (case [0, int a3] or [int a3, 0] = p and w.empty()) {
    sink(a3);
  }
}

void for_expanded(Pair p, std::vector<int> &w) {
  for (int i = 0; case [0, int a4] or [int a4, 0] = p and w.empty(); ++i) {
    sink(a4);
  }
}

void non_member_expanded(Pair p, std::vector<int> &w) {
  if (case [0, int a5] or [int a5, 0] = p and std::empty(w)) {
    sink(a5);
  }
}

void non_member_plain(Pair p, std::vector<int> &w) {
  if (case [0, int a6] = p and std::empty(w)) {
    sink(a6);
  }
}

void prefix_expanded(Pair p, std::vector<int> &w) {
  if (cnd() and case [0, int a7] or [int a7, 0] = p and w.empty()) {
    sink(a7);
  }
}

void second_part_expanded(Pair p, std::vector<int> &w) {
  if (case [0, int a8] or [int a8, 0] = p and cnd() and w.empty()) {
    sink(a8);
  }
}

void ignored_in_handler_expanded(Pair p, std::vector<int> &w) {
  if (case [0, int a9] or [int a9, 0] = p) {
    w.empty();
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]

void ignored_in_handler_plain(Pair p, std::vector<int> &w) {
  if (case [0, int a10] = p) {
    w.empty();
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]

void ignored_in_increment_expanded(Pair p, std::vector<int> &w) {
  for (int i = 0; case [0, int a11] or [int a11, 0] = p; w.empty()) {
    sink(a11);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:58: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]

void ignored_in_increment_plain(Pair p, std::vector<int> &w) {
  for (int i = 0; case [0, int a12] = p; w.empty()) {
    sink(a12);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:42: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
