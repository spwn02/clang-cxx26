// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t

// The function that holds the body of a do expression or of a match that is not
// in a function (a namespace-scope initializer) is not part of the program (see
// hidden-body-predefined-identifier-run.cpp): `__builtin_FUNCTION()` is what it
// is outside of a function, the empty string, and the name of a lambda or of a
// local class in the body does not have it as a scope. They read
// `__do_expr_body`. The values are those of the initializers without the body.

#include <stdio.h>
#include <string.h>

static int failed = 0;
#define EXPECT_SAME(NAME, A, B)                                               \
  do {                                                                        \
    if (strcmp((A), (B)) != 0) {                                              \
      printf("%s: got '%s', expected '%s'\n", NAME, (A), (B));                \
      failed = 1;                                                             \
    }                                                                         \
  } while (0)

inline const char *plain_function = __builtin_FUNCTION();
inline const char *do_function = do { do_return __builtin_FUNCTION(); };
inline const char *match_function = match (1) { case _ => __builtin_FUNCTION(); };

inline auto plain_lambda = [] { return __PRETTY_FUNCTION__; };
inline auto do_lambda = do { do_return [] { return __PRETTY_FUNCTION__; }; };

struct Plain {
  static const char *name() { return __PRETTY_FUNCTION__; }
};
inline const char *do_local_class = do {
  struct Plain {
    static const char *name() { return __PRETTY_FUNCTION__; }
  };
  do_return Plain::name();
};

int main() {
  EXPECT_SAME("function", do_function, plain_function);
  EXPECT_SAME("function of a match", match_function, plain_function);
  EXPECT_SAME("function is empty", do_function, "");
  EXPECT_SAME("lambda", do_lambda(), plain_lambda());
  EXPECT_SAME("lambda text", do_lambda(), "auto (lambda)::operator()() const");
  EXPECT_SAME("local class", do_local_class, Plain::name());
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
