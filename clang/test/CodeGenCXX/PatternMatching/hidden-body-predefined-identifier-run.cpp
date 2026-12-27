// RUN: %clangxx -std=c++29 -w %s -o %t
// RUN: %t

// The body of a do expression or of a match is a function that the compiler
// declares (its name is `__do_expr_body`), and that is not part of the program:
// where the expression is not in a function (a namespace-scope initializer, a
// default member initializer, a default argument) it is not in a function at
// all, and `__func__` and `__PRETTY_FUNCTION__` are what they are outside of one
// (the empty string, and "top level"). They named the hidden function. In a
// function body they name that function, which is the same either way.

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

const char *plain = __func__;
const char *via_do = do { do_return __func__; };
const char *via_match = match (1) { case _ => __func__; };
const char *plain_pretty = __PRETTY_FUNCTION__;
const char *via_do_pretty = do { do_return __PRETTY_FUNCTION__; };
const char *via_match_pretty = match (1) { case _ => __PRETTY_FUNCTION__; };

struct S {
  const char *plain = __func__;
  const char *via_do = do { do_return __func__; };
  const char *plain_pretty = __PRETTY_FUNCTION__;
  const char *via_do_pretty = do { do_return __PRETTY_FUNCTION__; };
};

const char *default_argument(const char *a = __func__,
                             const char *b = do { do_return __func__; }) {
  return strcmp(a, b) == 0 ? "same" : "different";
}

const char *in_function() {
  static const char *a = __func__;
  const char *b = do { do_return __func__; };
  return strcmp(a, b) == 0 && strcmp(b, "in_function") == 0 ? "same"
                                                              : "different";
}

int main() {
  EXPECT_SAME("do", via_do, plain);
  EXPECT_SAME("match", via_match, plain);
  EXPECT_SAME("do pretty", via_do_pretty, plain_pretty);
  EXPECT_SAME("match pretty", via_match_pretty, plain_pretty);
  EXPECT_SAME("name of the outside", plain, "");
  EXPECT_SAME("pretty name of the outside", plain_pretty, "top level");
  S s;
  EXPECT_SAME("member do", s.via_do, s.plain);
  EXPECT_SAME("member do pretty", s.via_do_pretty, s.plain_pretty);
  EXPECT_SAME("default argument", default_argument(), "same");
  EXPECT_SAME("function", in_function(), "same");
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
