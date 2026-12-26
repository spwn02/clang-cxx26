// RUN: %check_clang_tidy -std=c++29 %s readability-container-size-empty %t

// The rest of the condition of an if, while or for statement whose case
// condition selects between alternatives (an or-pattern) is in the
// instantiations of the case condition, and the statement holds the case
// condition alone. A size() in the rest of the condition is used as a boolean,
// as it is in the plain form, where the rest is the right operand of an '&&'.

namespace std {
template <typename T>
struct vector {
  unsigned long size() const;
  bool empty() const;
};
} // namespace std

struct Pair {
  int first;
  int second;
};

void sink(int);
bool cnd();

void if_expanded(Pair p, std::vector<int> &w) {
  if (case [0, int a1] or [int a1, 0] = p and w.size()) {
    sink(a1);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:47: warning: the 'empty' method should be used to check for emptiness instead of 'size' [readability-container-size-empty]
// CHECK-FIXES: {{^}}  if (case [0, int a1] or [int a1, 0] = p and !w.empty()) {

void if_plain(Pair p, std::vector<int> &w) {
  if (case [0, int a2] = p and w.size()) {
    sink(a2);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:32: warning: the 'empty' method should be used to check for emptiness instead of 'size' [readability-container-size-empty]
// CHECK-FIXES: {{^}}  if (case [0, int a2] = p and !w.empty()) {

void while_expanded(Pair p, std::vector<int> &w) {
  while (case [0, int a3] or [int a3, 0] = p and w.size()) {
    sink(a3);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:50: warning: the 'empty' method should be used to check for emptiness instead of 'size' [readability-container-size-empty]
// CHECK-FIXES: {{^}}  while (case [0, int a3] or [int a3, 0] = p and !w.empty()) {

void for_expanded(Pair p, std::vector<int> &w) {
  for (int i = 0; case [0, int a4] or [int a4, 0] = p and w.size(); ++i) {
    sink(a4);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:59: warning: the 'empty' method should be used to check for emptiness instead of 'size' [readability-container-size-empty]
// CHECK-FIXES: {{^}}  for (int i = 0; case [0, int a4] or [int a4, 0] = p and !w.empty(); ++i) {

void negated_expanded(Pair p, std::vector<int> &w) {
  if (case [0, int a5] or [int a5, 0] = p and !w.size()) {
    sink(a5);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:48: warning: the 'empty' method should be used to check for emptiness instead of 'size' [readability-container-size-empty]
// CHECK-FIXES: {{^}}  if (case [0, int a5] or [int a5, 0] = p and w.empty()) {

void negated_plain(Pair p, std::vector<int> &w) {
  if (case [0, int a6] = p and !w.size()) {
    sink(a6);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:33: warning: the 'empty' method should be used to check for emptiness instead of 'size' [readability-container-size-empty]
// CHECK-FIXES: {{^}}  if (case [0, int a6] = p and w.empty()) {

void second_part_expanded(Pair p, std::vector<int> &w) {
  if (case [0, int a7] or [int a7, 0] = p and cnd() and w.size()) {
    sink(a7);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:57: warning: the 'empty' method should be used to check for emptiness instead of 'size' [readability-container-size-empty]
// CHECK-FIXES: {{^}}  if (case [0, int a7] or [int a7, 0] = p and cnd() and !w.empty()) {

void used_as_a_number_expanded(Pair p, std::vector<int> &w) {
  if (case [0, int a8] or [int a8, 0] = p and w.size() > 3) {
    sink(a8);
  }
}
