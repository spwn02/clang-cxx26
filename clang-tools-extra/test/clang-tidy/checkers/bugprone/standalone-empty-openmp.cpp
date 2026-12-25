// RUN: %check_clang_tidy %s bugprone-standalone-empty %t -- -- -fopenmp

namespace std {
template <typename T>
struct vector {
  bool empty() const;
};

template <typename T>
bool empty(const T &);
} // namespace std

// The operand of a clause of an OpenMP directive is a used value, so the
// result of `empty()` there must not be reported.
void clause_operands(int n) {
  std::vector<int> vec;
#pragma omp parallel if (vec.empty())
  { n = 1; }
#pragma omp parallel if (std::empty(vec))
  { n = 1; }
#pragma omp parallel for if (parallel : vec.empty())
  for (int i = 0; i < n; ++i) {
  }
#pragma omp task final(vec.empty())
  { n = 2; }
#pragma omp parallel num_threads(vec.empty() ? 1 : 2)
  { n = 3; }
}

// What a directive applies to is a statement: a discarded `empty()` there
// still warns.
void associated_statement() {
  std::vector<int> vec;
#pragma omp critical
  vec.empty();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
#pragma omp master
  std::empty(vec);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: ignoring the result of 'std::empty' [bugprone-standalone-empty]
#pragma omp critical
  {
    vec.empty();
    // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
  }
}

void discarded() {
  std::vector<int> vec;
  vec.empty();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
}
