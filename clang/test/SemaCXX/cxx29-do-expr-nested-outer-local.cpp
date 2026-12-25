// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A do-expression nested in another one can name the variables of the outer
// one. Sema evaluates an expression statement such as `log += do { ... };` on
// its own, to look for overflow, with the body of the outer do-expression not
// running. The evaluator then looked for `log` in the frame of the inner
// do-expression, made up an lvalue naming a frame that holds no value for it
// and asserted ("missing value for local variable") when the inner body, or a
// destructor run at the end of it, read or wrote through it. Evaluating the
// whole outer do-expression was never wrong: a compiler built without
// assertions accepted these programs
// (https://github.com/spwn02/clang-cxx26/issues/613).

struct Tr {
  int *log;
  constexpr Tr(int *l) : log(l) {}
  constexpr ~Tr() { *log += 1; }
};

// The destructor of the temporary the inner do-expression extends runs when
// that do-expression ends, before `log += 5` reads `log`: 1 + 5. (The right
// operand of a compound assignment is sequenced before the left one.)
constexpr int Bns = do -> int {
  int log = 0;
  log += do {
    auto &&t = Tr(&log);
    do_return 5;
  };
  do_return log;
};
static_assert(Bns == 6);

constexpr int Direct = do -> int {
  int log = 0;
  log += do {
    log += 1;
    do_return 5;
  };
  do_return log;
};
static_assert(Direct == 6);

constexpr int ViaPointer = do -> int {
  int log = 0;
  int *p = &log;
  log += do {
    *p += 1;
    do_return 5;
  };
  do_return log;
};
static_assert(ViaPointer == 6);

constexpr int InFor = do -> int {
  int log = 0;
  for (int i = 0; i < 3; ++i)
    log += do {
      log += 1;
      do_return i;
    };
  do_return log;
};
static_assert(InFor == 6);

constexpr int InWhile = do -> int {
  int log = 0, i = 0;
  while (i < 3) {
    log += do {
      auto &&t = Tr(&log);
      do_return i;
    };
    ++i;
  }
  do_return log;
};
static_assert(InWhile == 6);

// The same at block scope and in a template, where the variables belong to a
// function.
void block_scope() {
  constexpr int B = do -> int {
    int log = 0;
    log += do {
      auto &&t = Tr(&log);
      do_return 5;
    };
    do_return log;
  };
  static_assert(B == 6);
}

template <class T> constexpr T in_template() {
  return do -> T {
    T log = 0;
    log += do {
      auto &&t = Tr(&log);
      do_return T(5);
    };
    do_return log;
  };
}
static_assert(in_template<int>() == 6);

template <class T> constexpr T Var = do -> T {
  T log = 0;
  log += do {
    log += 1;
    do_return T(5);
  };
  do_return log;
};
static_assert(Var<int> == 6);

// Reading a variable of the outer do-expression asserted as well.
constexpr int ReadsOuter = do -> int {
  int k = 7;
  int r = 0;
  r = do { do_return k + 1; };
  do_return r;
};
static_assert(ReadsOuter == 8);

constexpr int Const = do -> int {
  const int k = 7;
  int r = 0;
  r += do { do_return k + 1; };
  do_return r;
};
static_assert(Const == 8);
