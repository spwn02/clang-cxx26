// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t
// RUN: %t

// A match whose subject is a pack that an expansion outside the match expands
// (`match (qs) { ... } && ...`), run: the subject of the match that the
// expansion makes for each element is held (evaluated once) and matched, in a
// function body and in the predicate of a function contract specifier. It was
// diagnosed as "initializer contains unexpanded parameter pack" where the
// variable that holds the subject is declared. The values and the violations
// (observe: the evaluation goes on) are computed by hand.

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

#define EXPECT(CALL, VALUE, VIOLATIONS)                                       \
  do {                                                                        \
    int Before = violations;                                                  \
    auto Got = (CALL);                                                        \
    if (!(Got == (VALUE)) || violations - Before != (VIOLATIONS)) {           \
      ++failed;                                                               \
      printf("FAIL line %d: %s: got %g with %d violations, wanted %g with "   \
             "%d\n",                                                          \
             __LINE__, #CALL, (double)Got, violations - Before,               \
             (double)(VALUE), (VIOLATIONS));                                  \
    }                                                                         \
  } while (0)

// The subject is evaluated once for each element.
static int evaluations = 0;
static int counted(int v) {
  ++evaluations;
  return v;
}

template <class... Qs>
bool all_positive(Qs... qs) {
  return (match (qs) { case 0 => false; case auto w => w > 0; } && ...);
}

template <class... Qs>
int count_positive(Qs... qs) {
  return (match (qs) { case 0 => 0; case auto w => w > 0 ? 1 : 0; } + ...);
}

template <class... Qs>
int counted_subjects(Qs... qs) {
  return (match (counted(qs)) { case 0 => 0; case int w => w > 0 ? 1 : 0; } + ...);
}

template <class... Qs>
int with_contract(Qs... qs) pre((match (qs) { case 0 => false; case auto w => w > 0; } && ...)) { return sizeof...(Qs); }

int main() {
  EXPECT(all_positive(1, 2, 3), true, 0);
  EXPECT(all_positive(1, 0, 3), false, 0);
  EXPECT(all_positive(1, -1), false, 0);
  EXPECT(all_positive(2.5, 3L), true, 0);

  EXPECT(count_positive(1, -2, 3, 0), 2, 0);
  EXPECT(count_positive(5), 1, 0);

  // Each subject once: four elements, four evaluations.
  evaluations = 0;
  EXPECT(counted_subjects(1, 2, -3, 0), 2, 0);
  if (evaluations != 4) {
    ++failed;
    printf("FAIL: %d evaluations of the subjects, wanted 4\n", evaluations);
  }

  EXPECT(with_contract(1, 2, 3), 3, 0);
  EXPECT(with_contract(1, 0, 3), 3, 1);
  EXPECT(with_contract(-1), 1, 1);

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
