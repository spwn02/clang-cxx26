// RUN: %check_clang_tidy %s bugprone-standalone-empty %t -- -- -fopenacc

namespace std {
template <typename T>
struct vector {
  bool empty() const;
};

template <typename T>
bool empty(const T &);
} // namespace std

// The operand of a clause of an OpenACC construct is a used value, so the
// result of `empty()` there must not be reported.
void clause_operands(int n) {
  std::vector<int> vec;
#pragma acc parallel if (vec.empty())
  { n = 1; }
#pragma acc kernels if (vec.empty())
  { n = 1; }
#pragma acc serial if (std::empty(vec))
  { n = 1; }
#pragma acc data copy(n) if (vec.empty())
  { n = 1; }
#pragma acc update self(n) if (vec.empty())
#pragma acc wait async(vec.empty())
  n = 2;
}

void discarded() {
  std::vector<int> vec;
#pragma acc parallel
  {
    vec.empty();
    // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
  }
  vec.empty();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
}

// The statement a construct applies to is not an operand when it is the
// expression statement itself, without braces.
void discarded_without_braces() {
  std::vector<int> vec;
  int n = 0;
#pragma acc serial
  vec.empty();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
#pragma acc data copy(n) if (vec.empty())
  vec.empty();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
}

// The operands of a `wait` construct that are not clauses are children of the
// construct and are used values.
void wait_operands() {
  std::vector<int> vec;
#pragma acc wait(vec.empty())
#pragma acc wait(1, vec.empty())
#pragma acc wait(devnum: vec.empty() : queues: vec.empty())
}
