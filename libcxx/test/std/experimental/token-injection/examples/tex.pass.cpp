//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03 || c++11 || c++14 || c++17 || c++20 || c++23 || c++26

// ADDITIONAL_COMPILE_FLAGS: -I %{libcxx-dir}/../cxx26/examples/macros/include

// RUN: %{build}
// RUN: %{exec} %t.exe

// tex!: a formula written in TeX is a double expression; a part of it with no
// variables is computed by the macro (cxx26/examples/macros/include/tex.h).

#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>
#include <type_traits>

#include "tex.h"

// ------------------------------------------ constants, folded by the macro ----

constexpr double phi = tex!(\frac{1 + \sqrt{5}}{2});
static_assert(phi == (1 + std::sqrt(5.0)) / 2);
constexpr double v = tex!(\frac{4}{3} \pi \cdot 2^3);
static_assert(v == 4.0 / 3.0 * std::numbers::pi * 8);

// Operators associate to the left, as in C++.
static_assert(tex!(3 - 2 - 1) == 0.0);
static_assert(tex!(8 / 4 / 2) == 1.0);
static_assert(tex!(2 \cdot 3 / 4) == 1.5);
static_assert(tex!(10 / 4 \times 2) == 5.0);
static_assert(tex!(1 / 3 + 1 / 6) == 1.0 / 3 + 1.0 / 6);
// Implicit multiplication, with a fraction, a power and a root.
static_assert(tex!(\frac{1}{3}) == 1.0 / 3.0);
static_assert(tex!(\frac{1}{2} 6) == 3.0);
static_assert(tex!(2 \sqrt{16}) == 8.0);
static_assert(tex!(\sqrt{2}) == std::sqrt(2.0));
static_assert(tex!(\sqrt{2} \sqrt{2}) == std::sqrt(2.0) * std::sqrt(2.0));
// Powers.
static_assert(tex!(2^{-1}) == 0.5);
static_assert(tex!(2^10) == 1024.0);
static_assert(tex!(2^{10}) == 1024.0);
static_assert(tex!(1.1^5) == 1.1 * 1.1 * 1.1 * 1.1 * 1.1);
static_assert(tex!(10^{-2}) == 1.0 / (10.0 * 10.0));
static_assert(tex!(5^0) == 1.0);
static_assert(tex!(-2^2) == -4.0);
static_assert(tex!(\frac{1}{2}^2) == 0.25);
static_assert(tex!((1 + 1)^3) == 8.0);
// Signs and brackets.
static_assert(tex!(-3 + 5) == 2.0);
static_assert(tex!(1 - -1) == 2.0);
static_assert(tex!(3--2) == 5.0); // '--' is one token to the lexer
static_assert(tex!(3++2) == 5.0);
static_assert(tex!(\left(1 + 2\right) \cdot 3) == 9.0);
static_assert(tex!({1 + 2} 3) == 9.0);
static_assert(tex!(\pi) == std::numbers::pi);
static_assert(tex!(2.5 \times 4) == 10.0);
static_assert(tex!(.5 + .25) == 0.75);
static_assert(tex!(123456789012345) == 123456789012345.0);
static_assert(tex!(12345678901234567890) == 12345678901234567890.0);

// ------------------------------------------------- the produced type ----

constexpr double k = 1;
static_assert(std::is_same_v<decltype(tex!(k + 1)), double>);
static_assert(std::is_same_v<decltype(tex!(\pi)), double>);
static_assert(std::is_same_v<decltype(tex!(k)), double>);
static_assert(std::is_same_v<decltype(tex!(\sqrt{k})), double>);

// ---------------------------------------- variables in a constant expression ----

constexpr double quadratic(double a, double b, double c) { return tex!(\frac{-b + \sqrt{b^2 - 4ac}}{2a}); }
static_assert(quadratic(1, -3, 2) == 2.0);
constexpr double inverse_square(double r) { return tex!(r^{-2}); }
static_assert(inverse_square(2) == 0.25);

// ---------------------------------------- values in the hover texts ----

// A value as printf's %g writes it: six significant digits, trailing zeros and
// a trailing point dropped, an exponent below 1e-4 and from 1e6 on.
static_assert(tex_lib::format_value((1 + std::sqrt(5.0)) / 2) == "1.61803");
static_assert(tex_lib::format_value(std::sqrt(5.0)) == "2.23607");
static_assert(tex_lib::format_value(1 + std::sqrt(5.0)) == "3.23607");
static_assert(tex_lib::format_value(std::numbers::pi / 4) == "0.785398");
static_assert(tex_lib::format_value(2) == "2");
static_assert(tex_lib::format_value(1.5e7) == "1.5e+07");
// Rounding that carries into a new digit, and the limits of the plain form.
static_assert(tex_lib::format_value(999999.5) == "1e+06");
static_assert(tex_lib::format_value(0.9999995) == "1");
static_assert(tex_lib::format_value(100000) == "100000");
static_assert(tex_lib::format_value(1e6) == "1e+06");
static_assert(tex_lib::format_value(1234567) == "1.23457e+06");
static_assert(tex_lib::format_value(0.0001) == "0.0001");
static_assert(tex_lib::format_value(0.00012345678) == "0.000123457");
static_assert(tex_lib::format_value(1e-5) == "1e-05");
static_assert(tex_lib::format_value(1e300) == "1e+300");
static_assert(tex_lib::format_value(5e-324) == "4.94066e-324");
// Zero and signs.
static_assert(tex_lib::format_value(0) == "0");
static_assert(tex_lib::format_value(-0.0) == "-0");
static_assert(tex_lib::format_value(-2.5) == "-2.5");

// ----------------------------------------------------------- run time ----

int failures = 0;
void check(bool ok, int line) {
  if (!ok) {
    std::fprintf(stderr, "FAILED at line %d\n", line);
    ++failures;
  }
}
// (Not stringized: the backslashes of a formula are not valid escapes.)
#define CHECK(c) check((c), __LINE__)

int main(int, char**) {
  double a = 1, b = -3, c = 2, d = 2, alpha = 2, beta = 3, e = 10, lambda = 4;
  double x[3] = {1, 2, 4};
  int i = 1, j = 1;

  CHECK(tex!(\frac{-b + \sqrt{b^2 - 4ac}}{2a}) == 2.0);
  CHECK(tex!(\frac{\pi}{4} d^2) == std::numbers::pi);
  CHECK(tex!(2a) == 2.0);
  CHECK(tex!(\alpha \cdot \beta) == 6.0);
  CHECK(tex!(x_i + x_{i+1}) == 6.0);
  CHECK(tex!(2^{-1}) == 0.5);

  // Numbers and letters written together are split at the first letter.
  CHECK(tex!(4ac) == 8.0);
  CHECK(tex!(ab) == -3.0);
  CHECK(tex!(2e+3) == 23.0); // 2 * e + 3, not 2000
  CHECK(tex!(2e) == 20.0);
  CHECK(tex!(abc) == -6.0);
  // Subscripts.
  CHECK(tex!(x_1) == 2.0);
  CHECK(tex!(x_2 + x_0) == 5.0);
  CHECK(tex!(x_{i}) == 2.0);
  CHECK(tex!(x_{i+1}) == 4.0);
  CHECK(tex!(x_{2 * i}) == 4.0);
  CHECK(tex!(x_{(i + 1) - 1}) == 2.0);
  CHECK(tex!(x_ij) == 2.0 * 1.0); // TeX: x_i j
  CHECK(tex!(2 x_i^2) == 8.0);
  CHECK(tex!(x_ i) == 2.0);
  // Greek letters are the variables of that name; a Greek letter has a subscript too.
  CHECK(tex!(\alpha \beta) == 6.0);
  CHECK(tex!(\alpha^2 + \lambda) == 8.0);
  CHECK(tex!(\frac{\beta}{\alpha}) == 1.5);
  CHECK(tex!(\alpha 2) == 4.0);
  // The same variable as a letter of a longer token and as its own token.
  CHECK(tex!(a b) == tex!(ab));
  // Powers of expressions with variables.
  CHECK(tex!((a + c)^2) == 9.0);
  CHECK(tex!(b^{-1}) == -1.0 / 3.0);
  CHECK(tex!(b^0) == 1.0);
  CHECK(tex!(d^3) == 8.0);
  CHECK(tex!(\sqrt{d^2 + 2 d} \sqrt{d}) == std::sqrt(8.0) * std::sqrt(2.0));
  // Operators with variables associate to the left.
  CHECK(tex!(d - c - a) == -1.0);
  CHECK(tex!(8 / d / c) == 2.0);
  CHECK(tex!(a - b \cdot c) == 7.0);
  // Mixed constants and variables are evaluated in order.
  CHECK(tex!(0.1 + a + 0.2) == (0.1 + 1.0) + 0.2);
  // A formula in a larger expression, and inside a preprocessor macro's argument too.
  CHECK(2 * tex!(a + 1) == 4.0);
  CHECK(tex!(\left(a + 1\right) \times \left(c + 1\right)) == 6.0);
  return failures;
}
