// RUN: %clang_cc1 -std=c++29 -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++29 -include-pch %t.pch -fsyntax-only -verify %s

// The cases of the switch statements are numbered in each statement that an AST
// file has on its own: the size of the array in the type of the parameter 'p'
// is written twice, with the do-expression in it (an assertion, "SwitchCase
// recorded twice").

#ifndef HEADER
#define HEADER

template <class T>
int f(T t, char (*p)[sizeof(do {
        switch (sizeof(T)) {
        case 1:
          do_return 1;
        default:
          do_return 2;
        }
      })] = nullptr);

template <class T> constexpr int First = do {
  switch (sizeof(T)) {
  case 1:
    do_return 1;
  default:
    do_return 2;
  }
};

template <class T> constexpr int g(T t) {
  switch (t) {
  case 1:
    return 10;
  default:
    return 20;
  }
}

template <class T> constexpr int Second = do {
  switch (sizeof(T)) {
  case 4:
    do_return 7;
  default:
    do_return 8;
  }
};

struct Member {
  int a = do {
    switch (3) {
    case 3:
      do_return 50;
    default:
      do_return 60;
    }
  };
  int b = do {
    switch (4) {
    case 3:
      do_return 5;
    default:
      do_return 6;
    }
  };
};

#else

// expected-no-diagnostics
static_assert(First<char> == 1 && First<int> == 2);
static_assert(Second<char> == 8 && Second<int> == 7);
static_assert(g(1) == 10 && g(2) == 20);
static_assert(Member().a == 50 && Member().b == 6);
int i = f(1);

#endif
