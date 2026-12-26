// RUN: %check_clang_tidy -std=c++29 %s bugprone-suspicious-realloc-usage %t

// The statements of the handler of an if or while statement whose case condition
// selects between alternatives (an or-pattern) are in the instantiations of the
// condition: the statement holds an empty compound statement where the handler
// was written.

extern "C" void *realloc(void *, __SIZE_TYPE__);

struct Pair {
  int first;
  int second;
};

void *alias;

void handler_assigns_first(Pair v, void *p) {
  if (case [0, int a1] or [int a1, 0] = v) {
    alias = p;
  }
  p = realloc(p, 10);
}

void plain_handler_assigns_first(Pair v, void *p) {
  if (case [0, int a2] = v) {
    alias = p;
  }
  p = realloc(p, 10);
}

void no_assignment(Pair v, void *p) {
  if (case [0, int a3] or [int a3, 0] = v) {
  }
  p = realloc(p, 10);
}
// CHECK-MESSAGES: :[[@LINE-2]]:7: warning: 'p' may be set to null if 'realloc' fails, which may result in a leak of the original buffer [bugprone-suspicious-realloc-usage]

void handler_assigns_in_loop(Pair v, void *p) {
  while (case [0, int a4] or [int a4, 0] = v) {
    alias = p;
  }
  p = realloc(p, 10);
}
