// tex!: a formula written in TeX, as a double expression.
//
//   double root = tex!(\frac{-b + \sqrt{b^2 - 4ac}}{2a});
//   double area = tex!(\frac{\pi}{4} d^2);
//   double step = tex!(x_i + x_{i+1});                    // x[i] + x[(i + 1)]
//   constexpr double phi = tex!(\frac{1 + \sqrt{5}}{2});  // one literal
//
// A subset of TeX math: numbers; single-letter variables; subscripts (`x_i`,
// `x_1` and `x_{i+1}` mean `x[i]`, `x[1]` and `x[(i + 1)]`; the index is a C++
// integer expression); Greek letters (`\alpha` is the C++ variable `alpha`);
// `+ - \cdot \times /`; `\frac{a}{b}`; `^` with an integer exponent
// (`2^{-1}`); `\sqrt{x}`; `( )` and `\left( \right)`; `\pi`; and implicit
// multiplication of neighbours (`2a`, `ab`, `4ac`, `\frac{1}{2} d`). The
// letters are the C++ variables of the same names.
//
// TeX meaning wins when one token holds several things: an identifier of
// letters (`ab`) is a product of single-letter variables, a number glued to
// letters (`4ac`, `2e+3`) is split at its first letter (`4*a*c`, `2*e + 3`),
// and `_` starts a subscript of one letter or digit (`x_ij` is `x[i] * j`).
// `+`, `-`, `\cdot`, `\times`, `/` and implicit multiplication associate to
// the left; `-` before a factor is a sign, and `-b^2` is `-(b^2)`.
//
// A sub-tree without variables is evaluated by the macro, in the order of
// the C++ expression with the same operators (`4/3*pi*8` is `((4/3)*pi)*8`),
// and written as one exact double literal. A variable is
// `static_cast<double>(name)`, a power is repeated multiplication (a negative
// power is `1.0 / (...)`), and the whole expression has type double.
//
// A variable written as its own token (and a Greek letter after `\`) is the
// user's token, so an editor shows the C++ variable. A letter split out of a
// longer token (`a` in `4ac`) is made here: it carries the location of the
// generated code, not of the letter, so the editor cannot go to it, and an
// undeclared one is reported at the invocation.
//
// In an editor, hover on a command shows its documentation, and hover in the
// formula shows the formula in Unicode (`(π / 4) d² + b`), with its value when
// it is constant, after the value of each constant fraction, root, group or
// power around the cursor (`√5 = 2.23607`). Completing `\frac` and `\sqrt`
// inserts their brace groups, with a tab stop in each.

#ifndef TEX_H
#define TEX_H

#include <meta>
#include <__meta/token_locations.h>

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <debugging>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "macro_kit.h"

namespace tex_lib {

// A command (written `\name`), what the editor shows for it, and what
// completing it inserts when that is more than its name: a snippet.
struct command {
  std::string_view name, detail, doc, snippet = {};
};

inline constexpr command commands[] = {
    {"frac", "\\frac{a}{b}", "A fraction: the numerator a over the denominator b, each in braces.", "frac{$1}{$2}"},
    {"sqrt", "\\sqrt{x}", "The square root of x, in braces.", "sqrt{$1}"},
    {"cdot", "a \\cdot b", "Multiplication."},
    {"times", "a \\times b", "Multiplication."},
    {"left", "\\left( ... \\right)", "An opening parenthesis, closed by \\right)."},
    {"right", "\\left( ... \\right)", "The closing parenthesis of a \\left( group."},
    {"pi", "3.14159...", "The constant pi."},
};

// The Greek letters that are variables: `\alpha` is the C++ variable alpha.
// (`\upsilon` is left out: `\u` is a universal character name to the lexer,
// which warns about it.)
inline constexpr std::string_view greek_letters[] = {
    "alpha", "beta", "gamma", "delta", "epsilon", "zeta", "eta", "theta", "iota", "kappa", "lambda",
    "mu",    "nu",   "xi",    "rho",   "sigma",   "tau",  "phi", "chi",   "psi",  "omega"};

// A value as printf's %g writes it: six significant digits, trailing zeros
// dropped, an exponent below 1e-4 and from 1e6 on (1.61803, 0.785398, 2,
// 1.5e+07). The hover shows values so; std::format of a double is not
// constexpr here.
constexpr std::string format_value(double v) {
  if (v != v)
    return "nan";
  std::string out;
  if (std::bit_cast<std::uint64_t>(v) >> 63) {
    out += '-';
    v = -v;
  }
  if (v > std::numeric_limits<double>::max())
    return out + "inf";
  if (v == 0)
    return out + "0";
  auto power_of_ten = [](int k) { // exact up to 10^22
    double power = 1;
    for (int i = 0; i < k; ++i)
      power *= 10;
    return power;
  };
  auto scaled = [&](double x, int k) { // x * 10^k
    for (; k > 22; k -= 22)
      x *= 1e22;
    for (; k < -22; k += 22)
      x /= 1e22;
    return k < 0 ? x / power_of_ten(-k) : x * power_of_ten(k);
  };
  // a * b - p exactly, for p the double nearest a * b (Dekker's product, with
  // no fused multiply-add).
  auto product_error = [](double a, double b, double p) {
    constexpr double split = 134217729.0; // 2^27 + 1
    const double ca = split * a, ah = ca - (ca - a), al = a - ah;
    const double cb = split * b, bh = cb - (cb - b), bl = b - bh;
    return ((ah * bh - p) + ah * bl + al * bh) + al * bl;
  };
  int e = 0; // 10^e <= v < 10^(e + 1)
  while (scaled(v, -e) >= 10)
    ++e;
  while (scaled(v, -e) < 1)
    --e;
  // Six digits, rounded to nearest as printf rounds v's exact value. When one
  // exact power of ten scales v, `dropped` is what rounding the scaled value
  // lost: its sign settles a scaled value that ends in exactly .5, and a true
  // tie goes to even.
  const int k = 5 - e;
  const double six = scaled(v, k);
  double dropped = 0;
  if (k >= 0 && k <= 22) {
    dropped = product_error(v, power_of_ten(k), six);
  } else if (k < 0 && k >= -22) {
    const double power = power_of_ten(-k), product = six * power;
    dropped = (v - product) - product_error(six, power, product);
  }
  auto d = static_cast<std::uint64_t>(six);
  const double rest = six - static_cast<double>(d);
  if (rest > 0.5 || (rest == 0.5 && (dropped > 0 || (dropped == 0 && d % 2 == 1))))
    ++d;
  if (d >= 1000000) {
    d /= 10;
    ++e;
  }
  char digits[6];
  for (int i = 5; i >= 0; --i, d /= 10)
    digits[i] = static_cast<char>('0' + d % 10);
  std::size_t n = 6;
  while (n > 1 && digits[n - 1] == '0')
    --n;
  if (e < -4 || e >= 6) {
    out += digits[0];
    if (n > 1) {
      out += '.';
      out.append(digits + 1, n - 1);
    }
    out += e < 0 ? "e-" : "e+";
    const int a = e < 0 ? -e : e;
    if (a >= 100)
      out += static_cast<char>('0' + a / 100);
    out += static_cast<char>('0' + a / 10 % 10);
    out += static_cast<char>('0' + a % 10);
  } else if (e >= 0) {
    const auto whole = static_cast<std::size_t>(e) + 1;
    for (std::size_t i = 0; i < whole; ++i)
      out += i < n ? digits[i] : '0';
    if (n > whole) {
      out += '.';
      out.append(digits + whole, n - whole);
    }
  } else {
    out += "0.";
    out.append(static_cast<std::size_t>(-e - 1), '0');
    out.append(digits, n);
  }
  return out;
}

namespace detail {

// The entry of a command the parser handles. Every one has an entry (checked
// below); a name without one would read past the table, which stops the
// evaluation with an error instead of leaving a text out.
consteval const command& entry_of(std::string_view name) {
  std::size_t i = 0;
  while (commands[i].name != name)
    ++i;
  return commands[i];
}

static_assert(!entry_of("frac").doc.empty() && !entry_of("sqrt").doc.empty() && !entry_of("cdot").doc.empty() &&
                  !entry_of("times").doc.empty() && !entry_of("left").doc.empty() && !entry_of("right").doc.empty() &&
                  !entry_of("pi").doc.empty(),
              "every command the parser handles has its documentation");

// How the hover writes each Greek letter, in the order of greek_letters.
inline constexpr std::string_view greek_symbols[] = {"α", "β", "γ", "δ", "ε", "ζ", "η", "θ", "ι", "κ", "λ",
                                                     "μ", "ν", "ξ", "ρ", "σ", "τ", "φ", "χ", "ψ", "ω"};
static_assert(std::size(greek_symbols) == std::size(greek_letters));

// The symbol of a Greek letter (the parser asks only for those: past the
// table is an error, as for entry_of).
consteval std::string_view greek_symbol(std::string_view name) {
  std::size_t i = 0;
  while (greek_letters[i] != name)
    ++i;
  return greek_symbols[i];
}

inline constexpr std::string_view superscript_digits[] = {"⁰", "¹", "²", "³", "⁴", "⁵", "⁶", "⁷", "⁸", "⁹"};

// An exponent as written, in superscript when it has only digits, '-' and
// 'n'; otherwise ^(...).
consteval std::string superscript(std::string_view exponent) {
  std::string out;
  for (char c : exponent) {
    if (c >= '0' && c <= '9')
      out += superscript_digits[c - '0'];
    else if (c == '-')
      out += "⁻";
    else if (c == 'n')
      out += "ⁿ";
    else
      return "^(" + std::string(exponent) + ")";
  }
  return out;
}

namespace mx = std::meta::__x;
using std::meta::token;
using std::meta::token_sequence;

// ----------------------------------------------------------- arithmetic ----

// Arithmetic that says so instead of overflowing (an overflow is not a
// constant expression, so the evaluator would stop with no message of ours).
consteval double magnitude(double v) { return v < 0 ? -v : v; }
consteval std::optional<double> checked_mul(double a, double b) {
  if (magnitude(b) > 1 && magnitude(a) > std::numeric_limits<double>::max() / magnitude(b))
    return std::nullopt;
  return a * b;
}
consteval std::optional<double> checked_div(double a, double b) {
  if (b == 0 || (magnitude(b) < 1 && magnitude(a) > std::numeric_limits<double>::max() * magnitude(b)))
    return std::nullopt;
  return a / b;
}
consteval std::optional<double> checked_add(double a, double b) {
  const double max = std::numeric_limits<double>::max();
  if ((b > 0 && a > max - b) || (b < 0 && a < -max - b))
    return std::nullopt;
  return a + b;
}

// A double as one exact literal, in hex-float form so that it reads back to
// the same bits: 0x1.<13 hex digits>p<exponent>; a negative one in
// parentheses (a sign is not part of a literal). Written into a char array:
// the evaluator pays for every std::string operation.
consteval token_sequence literal(double v) {
  char text[40];
  std::size_t n = 0;
  const std::uint64_t bits = std::bit_cast<std::uint64_t>(v);
  const int biased = static_cast<int>((bits >> 52) & 0x7ff);
  const std::uint64_t mantissa = bits & ((std::uint64_t(1) << 52) - 1);
  const bool negative = (bits >> 63) != 0;
  if (negative) {
    text[n++] = '(';
    text[n++] = '-';
  }
  text[n++] = '0';
  text[n++] = 'x';
  int exponent = 0;
  if (biased == 0 && mantissa == 0) {
    text[n++] = '0';
  } else {
    text[n++] = biased == 0 ? '0' : '1'; // a subnormal has no leading 1
    text[n++] = '.';
    for (int shift = 48; shift >= 0; shift -= 4)
      text[n++] = "0123456789abcdef"[(mantissa >> shift) & 0xf];
    exponent = biased == 0 ? -1022 : biased - 1023;
  }
  text[n++] = 'p';
  text[n++] = exponent < 0 ? '-' : '+';
  const int digits = exponent < 0 ? -exponent : exponent;
  if (digits >= 1000)
    text[n++] = static_cast<char>('0' + digits / 1000);
  if (digits >= 100)
    text[n++] = static_cast<char>('0' + digits / 100 % 10);
  if (digits >= 10)
    text[n++] = static_cast<char>('0' + digits / 10 % 10);
  text[n++] = static_cast<char>('0' + digits % 10);
  if (negative)
    text[n++] = ')';
  return std::meta::tokenize(std::string_view(text, n));
}

// ------------------------------------------------------------- lexemes ----

enum class lex { number, letter, under, command, plus, minus, slash, caret, lbrace, rbrace, lparen, rparen, bad };

// A piece of the formula. One token of the user can be several (`4ac`, `2e+3`,
// `x_i`, `--`), and `\` with the command name is one.
struct lexeme {
  lex k = lex::bad;
  std::size_t first = 0, last = 0; // the user's tokens it comes from
  std::string_view text;           // as written (a command: its name)
  double value = 0;                // number
  bool integer = false;            // number: digits only
  token tok{};                     // letter: the token the C++ name is
};

// How a node is written in Unicode, from the loosest binding to the tightest:
// what decides the parentheses around it. An atom is a number, a letter (with
// its subscript) or a symbol command (\pi, a Greek letter).
enum class form { sum, quotient, product, negation, tight, atom };

// A parsed piece of the formula: its code, or its value when it has no
// variable (then `code` is empty until the value is needed as a literal).
struct node {
  bool constant = false;
  double value = 0;
  token_sequence code; // atomic: a variable, a literal or a parenthesized expression
  std::size_t first = 0, last = 0; // the user's tokens it covers
  std::size_t shown = 0, shown_end = 0; // its Unicode: the parser's unicode_[shown, shown_end)
  form shape = form::atom;
  bool has_text = false; // a hover text with its value covers its tokens
};

consteval bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
consteval bool is_digit(char c) { return c >= '0' && c <= '9'; }

// The parse of an invocation. The first error stops it: it is reported at the
// user's token (or range of tokens) at fault, and every function then returns
// at once.
class parser {
public:
  consteval explicit parser(token_sequence ts) : t_(ts.begin(), ts.size()), n_(ts.size()) {
    sp_.reserve(n_);
    std::size_t room = 1; // a lexeme is made of at least a character
    for (std::size_t i = 0; i < n_; ++i) {
      sp_.push_back(std::meta::stringize(t_[i]));
      room += sp_.back().size();
    }
    lex_.resize(room);
    lex_all();
    match_brackets();
  }

  // The expression, or an empty sequence after an error (see failed()).
  consteval token_sequence run() {
    limit_ = count_;
    node result = parse_sum();
    if (!failed_ && p_ < limit_)
      unexpected(lex_[p_]);
    if (failed_)
      return {};
    // The whole formula's hover text, over the whole argument.
    std::string text = unicode_of(result);
    if (result.constant)
      text += " = " + format_value(result.value);
    (void)mx::__hover(t_[0], t_[n_ - 1], text);
    return result.constant ? literal(result.value) : result.code;
  }

  consteval bool failed() const { return failed_; }

  // The recovery of a failed invocation: a do expression with every variable
  // the user wrote as a token of its own (a letter, or a Greek command), each
  // once and in order and each a statement of its own (an undeclared one drops
  // only its own statement), that yields the type the expansion has. (The
  // parse stops at its first error, so the lexemes are read, not the parse.)
  consteval token_sequence recovery() const {
    token_sequence variables;
    for (std::size_t i = 0; i < count_; ++i) {
      const lexeme& l = lex_[i];
      if (l.k == lex::letter && sp_[l.first].size() == 1)
        variables += ^^{ (void)(\(l.tok)); };
      else if (l.k == lex::command && is_greek(l.text))
        variables += ^^{ (void)(\(l.tok)); };
    }
    return ^^{ do { \(variables) do_return 0.0; } };
  }

private:
  std::span<const token> t_;
  std::size_t n_;
  std::vector<std::string_view> sp_;
  std::vector<lexeme> lex_; // sized once: the first count_ are the lexemes
  std::size_t count_ = 0;
  std::vector<std::size_t> match_; // the matching bracket of a bracket lexeme
  token made_[52] = {};            // letters made on first use
  bool have_[52] = {};
  std::size_t p_ = 0;     // the lexeme being parsed
  std::size_t limit_ = 0; // one past the last lexeme of the group being parsed
  bool failed_ = false;
  // The formula in Unicode, as the hover writes it: the first unicode_size_
  // characters. The parse reads the formula in order and each node appends
  // its own text as it is parsed, so a node is a range of this string (two
  // offsets, not a string of its own: a node is copied often). The characters
  // are copied one by one, not appended: a long formula stays within the
  // evaluation's step limit.
  std::string unicode_;
  std::size_t unicode_size_ = 0;

  static constexpr std::size_t none = static_cast<std::size_t>(-1);

  // ---------------------------------------------------------------- lexing ----

  consteval lexeme& push(lex k, std::size_t first, std::size_t last, std::string_view text) {
    lexeme& l = lex_[count_++];
    l.k = k;
    l.first = first;
    l.last = last;
    l.text = text;
    return l;
  }

  consteval token made_letter(char c) {
    const std::size_t at = c >= 'a' ? c - 'a' : 26 + (c - 'A');
    if (!have_[at]) {
      made_[at] = std::meta::id(std::string(1, c));
      have_[at] = true;
    }
    return made_[at];
  }

  // The pieces of every user token. (A switch on the first character: a
  // string comparison costs the evaluator more than the whole token.)
  consteval void lex_all() {
    for (std::size_t i = 0; i < n_; ++i) {
      const std::string_view s = sp_[i];
      const char c = s.empty() ? '\0' : s[0];
      const bool one = s.size() == 1;
      if (is_letter(c) || c == '_' || is_digit(c) || (c == '.' && s.size() > 1 && is_digit(s[1]))) {
        lex_word(i, s); // an identifier, a keyword or a number; anything else in it is a bad piece
      } else if (c == '\\' && one) {
        if (i + 1 < n_ && macro_kit::is_name(t_[i + 1])) {
          push(lex::command, i, i + 1, sp_[i + 1]).tok = t_[i + 1];
          ++i;
        } else {
          push(lex::bad, i, i, s);
        }
      } else if ((c == '+' || c == '-') && (one || (s.size() == 2 && s[1] == c))) {
        // '+', '-', and the lexer's '++' and '--' (two signs)
        for (std::size_t k = 0; k < s.size(); ++k)
          push(c == '+' ? lex::plus : lex::minus, i, i, s.substr(0, 1));
      } else if (one && c == '/') {
        push(lex::slash, i, i, s);
      } else if (one && c == '^') {
        push(lex::caret, i, i, s);
      } else if (one && c == '{') {
        push(lex::lbrace, i, i, s);
      } else if (one && c == '}') {
        push(lex::rbrace, i, i, s);
      } else if (one && c == '(') {
        push(lex::lparen, i, i, s);
      } else if (one && c == ')') {
        push(lex::rparen, i, i, s);
      } else {
        push(lex::bad, i, i, s);
      }
    }
  }

  // A word: an identifier or a number, as the lexer made it, cut into letters,
  // numbers, subscript marks and (inside a number such as 2e+3) signs.
  consteval void lex_word(std::size_t i, std::string_view s) {
    bool after_under = false;
    for (std::size_t pos = 0; pos < s.size();) {
      const char c = s[pos];
      if (is_letter(c)) {
        push(lex::letter, i, i, s.substr(pos, 1)).tok = s.size() == 1 ? t_[i] : made_letter(c);
        ++pos;
        after_under = false;
      } else if (is_digit(c) || (c == '.' && pos + 1 < s.size() && is_digit(s[pos + 1]))) {
        const std::size_t begin = pos;
        if (after_under) {
          ++pos; // a subscript is one digit
        } else {
          while (pos < s.size() && is_digit(s[pos]))
            ++pos;
          if (pos < s.size() && s[pos] == '.') {
            ++pos;
            while (pos < s.size() && is_digit(s[pos]))
              ++pos;
          }
        }
        push_number(i, s, begin, pos);
        after_under = false;
      } else if (c == '_') {
        push(lex::under, i, i, s.substr(pos, 1));
        ++pos;
        after_under = true;
      } else if ((c == '+' || c == '-') && pos > 0 &&
                 (s[pos - 1] == 'e' || s[pos - 1] == 'E' || s[pos - 1] == 'p' || s[pos - 1] == 'P')) {
        push(c == '+' ? lex::plus : lex::minus, i, i, s.substr(pos, 1));
        ++pos;
      } else {
        push(lex::bad, i, i, s); // not a letter, digit or '_': the word is no formula
        return;
      }
    }
  }

  // The number written in s[begin, end).
  consteval void push_number(std::size_t i, std::string_view s, std::size_t begin, std::size_t end) {
    lexeme& l = push(lex::number, i, i, s.substr(begin, end - begin));
    l.integer = true;
    for (std::size_t k = begin; k < end; ++k)
      if (s[k] == '.')
        l.integer = false;
    if (begin == 0 && end == s.size()) // (a word such as 2x or x_1 is no number)
      (void)mx::__role(t_[i], mx::__semantic_token_kind::number);
    if (l.integer && end - begin <= 15) {
      for (std::size_t k = begin; k < end; ++k)
        l.value = l.value * 10 + (s[k] - '0');
    } else if (begin == 0 && end == s.size()) {
      l.value = macro_kit::number_value(t_[i]).value_or(0);
    } else {
      l.value = macro_kit::number_value(std::meta::tokenize(l.text)[0]).value_or(0);
    }
  }

  consteval void match_brackets() {
    match_.assign(count_, none);
    std::vector<std::size_t> open;
    for (std::size_t i = 0; i < count_; ++i) {
      const lex k = lex_[i].k;
      if (k == lex::lbrace || k == lex::lparen) {
        open.push_back(i);
      } else if ((k == lex::rbrace || k == lex::rparen) && !open.empty()) {
        match_[open.back()] = i;
        match_[i] = open.back();
        open.pop_back();
      }
    }
  }

  // --------------------------------------------------------------- errors ----

  consteval void fail(std::size_t first, std::size_t last, std::string message, mx::__diagnostic_fixit fix = {}) {
    if (failed_)
      return;
    failed_ = true;
    if (first == last)
      (void)mx::__error(t_[first], message, fix);
    else
      (void)mx::__error(t_[first], t_[last], message, fix);
  }

  consteval void fail(const lexeme& at, std::string message, mx::__diagnostic_fixit fix = {}) {
    fail(at.first, at.last, std::move(message), fix);
  }

  // The lexeme as written, for a message.
  consteval std::string described(const lexeme& l) const {
    return (l.k == lex::command ? "\\" : "") + std::string(l.text);
  }

  consteval void unexpected(const lexeme& l) {
    if (l.k == lex::bad && l.text == "\\")
      fail(l, "expected a command name after '\\'");
    else
      fail(l, "unexpected '" + described(l) + "'");
  }

  consteval void out_of_range(std::size_t first, std::size_t last) { fail(first, last, "value is out of range"); }

  // ----------------------------------------------------------------- nodes ----

  consteval bool at_end() const { return p_ >= limit_; }

  consteval node constant(double value, std::size_t first, std::size_t last) const {
    node n;
    n.constant = true;
    n.value = value;
    n.first = first;
    n.last = last;
    return n;
  }

  consteval node expression(token_sequence code, std::size_t first, std::size_t last) const {
    node n;
    n.code = std::move(code);
    n.first = first;
    n.last = last;
    return n;
  }

  // Appends to the Unicode.
  consteval void write(std::string_view s) {
    if (unicode_size_ + s.size() > unicode_.size())
      unicode_.resize(2 * (unicode_size_ + s.size()));
    char* out = unicode_.data();
    for (char c : s)
      out[unicode_size_++] = c;
  }

  // The node is what was written from `from` on.
  consteval void shown_from(node& n, std::size_t from) const {
    n.shown = from;
    n.shown_end = unicode_size_;
  }

  // Puts the node written last in parentheses, when `parenthesized`. (The
  // offsets of the nodes inside it move; none is read again.)
  consteval void enclose(node& n, bool parenthesized) {
    if (!parenthesized)
      return;
    const std::size_t end = unicode_size_;
    write("()");
    char* out = unicode_.data();
    for (std::size_t i = end; i > n.shown; --i)
      out[i] = out[i - 1];
    out[n.shown] = '(';
    out[end + 1] = ')';
    n.shown_end = unicode_size_;
  }

  consteval std::string unicode_of(const node& n) const { return unicode_.substr(n.shown, n.shown_end - n.shown); }

  // An atom of the formula, as the hover writes it.
  consteval node atom(node n, std::string_view shown) {
    const std::size_t from = unicode_size_;
    write(shown);
    shown_from(n, from);
    return n;
  }

  // A number: its value, written as it is in the formula.
  consteval node number(const lexeme& l) { return atom(constant(l.value, l.first, l.last), l.text); }

  // The node's code, a literal if it has none.
  consteval token_sequence code_of(const node& n) const { return n.constant ? literal(n.value) : n.code; }

  // A command is a macro (its role), and its hover text is its documentation.
  consteval void mark_command(const lexeme& command) {
    (void)mx::__role(t_[command.first], t_[command.last], mx::__semantic_token_kind::macro);
    (void)mx::__hover(t_[command.first], t_[command.last], entry_of(command.text).doc);
  }

  // The hover text of a constant node: its formula and value. Not for the
  // whole formula (run() writes that one), for an atom or a group around one,
  // or for a node that has the text already (a group around a fraction).
  consteval void value_text(node& n) {
    if (!n.constant || n.has_text || n.shape == form::atom || (n.first == 0 && n.last == n_ - 1))
      return;
    (void)mx::__hover(t_[n.first], t_[n.last], unicode_of(n) + " = " + format_value(n.value));
    n.has_text = true;
  }

  // Can this lexeme begin an operand (a factor of a product)?
  consteval bool starts_factor(const lexeme& l) const {
    switch (l.k) {
    case lex::number:
    case lex::letter:
    case lex::lbrace:
    case lex::lparen:
      return true;
    case lex::command:
      return l.text != "cdot" && l.text != "times" && l.text != "right";
    default:
      return false;
    }
  }

  // Can this lexeme begin an operand: a factor or a sign? (A lexeme that
  // is nothing is reported as itself, not as a missing operand.)
  consteval bool begins_operand(const lexeme& l) const {
    return starts_factor(l) || l.k == lex::plus || l.k == lex::minus || l.k == lex::bad;
  }

  // ------------------------------------------------------------ expressions ----

  // A sum: products joined by '+' and '-', evaluated left to right.
  consteval node parse_sum() {
    node acc = parse_product();
    token_sequence chain; // acc and the terms after it, once a variable is in
    bool open = false;
    while (!failed_ && !at_end() && (lex_[p_].k == lex::plus || lex_[p_].k == lex::minus)) {
      const lexeme op = lex_[p_++];
      if (at_end() || !begins_operand(lex_[p_])) {
        fail(op, "expected an operand after '" + std::string(op.text) + "'");
        return {};
      }
      const bool subtract = op.k == lex::minus;
      write(subtract ? " − " : " + ");
      node rhs = parse_product();
      if (failed_)
        return {};
      if (!open && acc.constant && rhs.constant) {
        const std::optional<double> total = checked_add(acc.value, subtract ? -rhs.value : rhs.value);
        if (!total) {
          out_of_range(acc.first, rhs.last);
          return {};
        }
        acc.value = *total;
      } else {
        if (!open) {
          chain = code_of(acc);
          open = true;
          acc.constant = false;
        }
        if (subtract)
          chain += ^^{ - \(code_of(rhs)) };
        else
          chain += ^^{ + \(code_of(rhs)) };
      }
      acc.last = rhs.last;
      enclose(rhs, rhs.shape == form::sum || rhs.shape == form::negation);
      acc.shown_end = unicode_size_;
      acc.shape = form::sum;
      acc.has_text = false;
    }
    if (open)
      acc.code = ^^{ (\(chain)) };
    return acc;
  }

  // A product: factors joined by '\cdot', '\times', '/' or nothing.
  consteval node parse_product() {
    node acc = parse_signed();
    token_sequence chain;
    bool open = false;
    while (!failed_ && !at_end()) {
      const lexeme op = lex_[p_];
      const bool written = (op.k == lex::command && (op.text == "cdot" || op.text == "times")) || op.k == lex::slash;
      if (!written && !starts_factor(op))
        break;
      const char how = op.k == lex::slash ? '/' : '*';
      if (written) {
        if (op.k == lex::command)
          mark_command(op);
        ++p_;
        if (at_end() || !begins_operand(lex_[p_])) {
          fail(op, "expected an operand after '" + described(op) + "'");
          return {};
        }
      }
      // Implicit multiplication is one space: (π / 4) d².
      enclose(acc, acc.shape == form::sum || acc.shape == form::quotient);
      write(!written ? " " : op.k == lex::slash ? " / " : op.text == "cdot" ? " · " : " × ");
      node rhs = written ? parse_signed() : parse_power();
      if (failed_)
        return {};
      if (how == '/' && rhs.constant && rhs.value == 0) {
        fail(rhs.first, rhs.last, "division by zero");
        return {};
      }
      if (!open && acc.constant && rhs.constant) {
        const std::optional<double> value =
            how == '*' ? checked_mul(acc.value, rhs.value) : checked_div(acc.value, rhs.value);
        if (!value) {
          out_of_range(acc.first, rhs.last);
          return {};
        }
        acc.value = *value;
      } else {
        if (!open) {
          chain = code_of(acc);
          open = true;
          acc.constant = false;
        }
        if (how == '*')
          chain += ^^{ * \(code_of(rhs)) };
        else
          chain += ^^{ / \(code_of(rhs)) };
      }
      acc.last = rhs.last;
      enclose(rhs, rhs.shape <= form::negation);
      acc.shown_end = unicode_size_;
      acc.shape = how == '/' ? form::quotient : form::product;
      acc.has_text = false;
    }
    if (open)
      acc.code = ^^{ (\(chain)) };
    return acc;
  }

  // A factor with its signs: '-b^2' is -(b^2).
  consteval node parse_signed() {
    if (at_end() || (lex_[p_].k != lex::plus && lex_[p_].k != lex::minus))
      return parse_power();
    const lexeme sign = lex_[p_++];
    if (at_end() || !begins_operand(lex_[p_])) {
      fail(sign, "expected an operand after '" + std::string(sign.text) + "'");
      return {};
    }
    const std::size_t from = unicode_size_;
    if (sign.k == lex::minus)
      write("−");
    node operand = parse_signed();
    if (failed_ || sign.k == lex::plus)
      return operand;
    operand.first = sign.first;
    enclose(operand, operand.shape <= form::negation);
    shown_from(operand, from);
    operand.shape = form::negation;
    operand.has_text = false;
    if (operand.constant) {
      operand.value = -operand.value;
      return operand;
    }
    operand.code = ^^{ (-\(operand.code)) };
    return operand;
  }

  // An atom with its '^' exponent, an integer written alone or in braces.
  consteval node parse_power() {
    node base = parse_atom();
    if (failed_ || at_end() || lex_[p_].k != lex::caret)
      return base;
    const lexeme caret = lex_[p_++];
    long long exponent = 0;
    std::size_t exponent_first = caret.first, exponent_last = caret.last;
    std::string written; // the exponent, as written
    if (at_end()) {
      fail(caret, "exponent must be an integer");
      return {};
    }
    if (lex_[p_].k == lex::lbrace && match_[p_] != none && match_[p_] < limit_) {
      const std::size_t open = p_, close = match_[p_];
      std::size_t i = open + 1;
      const bool negative = i < close && lex_[i].k == lex::minus;
      if (negative)
        ++i;
      if (i + 1 != close || lex_[i].k != lex::number || !lex_[i].integer) {
        if (i < close)
          fail(lex_[i], "exponent must be an integer");
        else
          fail(lex_[open].first, lex_[close].last, "exponent must be an integer");
        return {};
      }
      exponent = integer_exponent(lex_[i], negative);
      written = (negative ? "-" : "") + std::string(lex_[i].text);
      exponent_first = lex_[open].first;
      exponent_last = lex_[close].last;
      p_ = close + 1;
    } else if (lex_[p_].k == lex::number && lex_[p_].integer) {
      exponent = integer_exponent(lex_[p_], false);
      written = lex_[p_].text;
      exponent_first = lex_[p_].first;
      exponent_last = lex_[p_].last;
      ++p_;
    } else {
      fail(lex_[p_], "exponent must be an integer");
      return {};
    }
    if (exponent > 64 || exponent < -64) {
      fail(exponent_first, exponent_last, "exponent is out of range");
      return {};
    }
    node result = power(base, exponent, exponent_last);
    if (failed_)
      return {};
    enclose(base, base.shape != form::atom);
    write(superscript(written));
    shown_from(result, base.shown);
    result.shape = form::tight;
    value_text(result);
    return result;
  }

  // The exponent a number lexeme stands for; one that is too big for the
  // range check (and for a long long) is 65.
  consteval long long integer_exponent(const lexeme& l, bool negative) const {
    const long long n = l.value > 64 ? 65 : static_cast<long long>(l.value);
    return negative ? -n : n;
  }

  // base^exponent as repeated multiplication, left to right.
  consteval node power(const node& base, long long exponent, std::size_t exponent_last) {
    const long long count = exponent < 0 ? -exponent : exponent;
    if (exponent == 0)
      return constant(1.0, base.first, exponent_last);
    if (base.constant) {
      double product = base.value;
      for (long long k = 1; k < count; ++k) {
        const std::optional<double> next = checked_mul(product, base.value);
        if (!next) {
          out_of_range(base.first, exponent_last);
          return {};
        }
        product = *next;
      }
      if (exponent < 0) {
        const std::optional<double> inverse = checked_div(1.0, product);
        if (!inverse) {
          fail(base.first, exponent_last, product == 0 ? "division by zero" : "value is out of range");
          return {};
        }
        product = *inverse;
      }
      return constant(product, base.first, exponent_last);
    }
    token_sequence code = base.code;
    if (count > 1) {
      token_sequence product = base.code;
      for (long long k = 1; k < count; ++k)
        product += ^^{ * \(base.code) };
      code = ^^{ (\(product)) };
    }
    if (exponent < 0)
      code = ^^{ (1.0 / \(code)) };
    return expression(std::move(code), base.first, exponent_last);
  }

  // ------------------------------------------------------------------ atoms ----

  consteval node parse_atom() {
    if (at_end()) {
      fail(lex_[p_ - 1], "expected an operand");
      return {};
    }
    const lexeme l = lex_[p_];
    switch (l.k) {
    case lex::number:
      ++p_;
      if (!(l.value <= std::numeric_limits<double>::max())) { // too many digits
        out_of_range(l.first, l.last);
        return {};
      }
      return number(l);
    case lex::letter:
      return parse_variable(l.tok, l.text, l.first, l.last);
    case lex::command:
      return parse_command(l);
    case lex::lbrace:
    case lex::lparen:
      return parse_group(p_, match_[p_], match_[p_], l.first);
    default:
      unexpected(l);
      return {};
    }
  }

  // The group opened at lexeme `open`: its content is the lexemes up to
  // `inner_end`, and it is closed at `close`. `first` is the first user
  // token the group covers.
  consteval node parse_group(std::size_t open, std::size_t close, std::size_t inner_end, std::size_t first) {
    if (close == none || close >= limit_) {
      unexpected(lex_[open]);
      return {};
    }
    if (open + 1 >= inner_end) {
      const bool brace = lex_[open].k == lex::lbrace;
      fail(first, lex_[close].last, std::string("expected a formula in '") + (brace ? "{}" : "()") + "'");
      return {};
    }
    const std::size_t saved_limit = limit_;
    p_ = open + 1;
    limit_ = inner_end;
    node inner = parse_sum();
    if (!failed_ && p_ < limit_)
      unexpected(lex_[p_]);
    limit_ = saved_limit;
    p_ = close + 1;
    if (failed_)
      return {};
    inner.first = first;
    inner.last = lex_[close].last;
    // The group's value text, unless the node inside has one already (a
    // fraction, a root, a power or a group: has_text): {\frac{1}{2}} + 1 shows
    // 1 / 2 = 0.5 once, over the \frac, and nothing more over the braces.
    value_text(inner);
    return inner;
  }

  // A variable: the user's token or a made one, with an optional subscript.
  // `shown` is how the hover writes it.
  consteval node parse_variable(token name, std::string_view shown, std::size_t first, std::size_t last) {
    ++p_;
    if (at_end() || lex_[p_].k != lex::under)
      return atom(expression(^^{ static_cast<double>(\(name)) }, first, last), shown);
    const lexeme under = lex_[p_++];
    token_sequence index;
    std::size_t index_last;
    if (!at_end() && lex_[p_].k == lex::lbrace && match_[p_] != none && match_[p_] < limit_) {
      // x_{...}: the C++ integer expression between the braces, as written.
      const std::size_t open = lex_[p_].first, close = lex_[match_[p_]].first;
      if (close == open + 1) {
        fail(open, close, "expected a formula in '{}'");
        return {};
      }
      for (std::size_t k = open + 1; k < close; ++k) {
        if (!integer_expression_token(k)) {
          fail(k, k, "a subscript must be an integer expression");
          return {};
        }
        index += t_[k];
      }
      index_last = close;
      p_ = match_[p_] + 1;
      node n = atom(expression(^^{ static_cast<double>(\(name)[(\(index))]) }, first, index_last), shown);
      write("_{");
      for (std::size_t k = open + 1; k < close; ++k)
        write(sp_[k]);
      write("}");
      shown_from(n, n.shown);
      return n;
    }
    std::string_view subscript;
    if (!at_end() && lex_[p_].k == lex::letter) {
      index = ^^{ \(lex_[p_].tok) };
      subscript = lex_[p_].text;
      index_last = lex_[p_].last;
      ++p_;
    } else if (!at_end() && lex_[p_].k == lex::number && lex_[p_].integer) {
      index = std::meta::tokenize(static_cast<long long>(lex_[p_].value));
      subscript = lex_[p_].text;
      index_last = lex_[p_].last;
      ++p_;
    } else {
      fail(under, "expected a subscript after '_'");
      return {};
    }
    node n = atom(expression(^^{ static_cast<double>(\(name)[\(index)]) }, first, index_last), shown);
    write("_");
    write(subscript);
    shown_from(n, n.shown);
    return n;
  }

  // A token of an index in braces: a name, an integer, or + - * / % ( ).
  consteval bool integer_expression_token(std::size_t k) const {
    const auto kind = std::meta::token_kind_of(t_[k]);
    if (kind == std::meta::token_kind::identifier || kind == std::meta::token_kind::keyword)
      return true;
    if (kind == std::meta::token_kind::literal)
      return macro_kit::integer_value(t_[k]).has_value();
    const std::string_view s = sp_[k];
    return s == "+" || s == "-" || s == "*" || s == "/" || s == "%" || s == "(" || s == ")";
  }

  // The group lexemes of a command's argument: the `{` at p_, with a
  // matching '}' inside the current group.
  consteval bool at_argument() const {
    return !at_end() && lex_[p_].k == lex::lbrace && match_[p_] != none && match_[p_] < limit_;
  }

  consteval node parse_command(const lexeme& command) {
    const std::string_view name = command.text;
    if (name == "pi") {
      mark_command(command);
      ++p_;
      return atom(constant(std::numbers::pi_v<double>, command.first, command.last), "π");
    }
    if (name == "frac")
      return parse_frac(command);
    if (name == "sqrt")
      return parse_sqrt(command);
    if (name == "left")
      return parse_left(command);
    if (is_greek(name))
      return parse_variable(command.tok, greek_symbol(name), command.first, command.last);
    if (name == "cdot" || name == "times" || name == "right") {
      unexpected(command);
      return {};
    }
    unknown_command(command);
    return {};
  }

  consteval bool is_greek(std::string_view name) const {
    for (std::string_view g : greek_letters)
      if (g == name)
        return true;
    return false;
  }

  consteval void unknown_command(const lexeme& command) {
    std::vector<std::string_view> names;
    for (const tex_lib::command& c : commands)
      names.push_back(c.name);
    for (std::string_view g : greek_letters)
      names.push_back(g);
    const std::string_view near = macro_kit::closest(command.text, names);
    std::string message = "unknown command '\\" + std::string(command.text) + "'";
    if (near.empty()) {
      fail(command, message);
    } else {
      const std::string replacement = "\\" + std::string(near);
      fail(command, message + "; did you mean '" + replacement + "'?",
           mx::__replace(t_[command.first], t_[command.last], replacement));
    }
  }

  // \frac{a}{b}: a / b.
  consteval node parse_frac(const lexeme& command) {
    mark_command(command);
    ++p_;
    if (!at_argument()) {
      fail(command, "\\frac expects 2 arguments");
      return {};
    }
    const std::size_t first_close = match_[p_];
    if (first_close + 1 >= limit_ || lex_[first_close + 1].k != lex::lbrace || match_[first_close + 1] == none ||
        match_[first_close + 1] >= limit_) {
      fail(command, "\\frac expects 2 arguments", mx::__insert_after(t_[lex_[first_close].first], "{}"));
      return {};
    }
    const std::size_t numerator_open = p_;
    const std::size_t from = unicode_size_;
    node numerator = parse_group(numerator_open, first_close, first_close, lex_[numerator_open].first);
    if (failed_)
      return {};
    enclose(numerator, numerator.shape != form::atom);
    write(" / ");
    node denominator = parse_group(p_, match_[p_], match_[p_], lex_[p_].first);
    if (failed_)
      return {};
    enclose(denominator, denominator.shape != form::atom);
    if (denominator.constant && denominator.value == 0) {
      fail(denominator.first, denominator.last, "division by zero");
      return {};
    }
    node result;
    if (numerator.constant && denominator.constant) {
      const std::optional<double> value = checked_div(numerator.value, denominator.value);
      if (!value) {
        out_of_range(command.first, denominator.last);
        return {};
      }
      result = constant(*value, command.first, denominator.last);
    } else {
      result = expression(^^{ (\(code_of(numerator)) / \(code_of(denominator))) }, command.first, denominator.last);
    }
    shown_from(result, from);
    result.shape = form::quotient;
    value_text(result);
    return result;
  }

  // \sqrt{x}: the square root.
  consteval node parse_sqrt(const lexeme& command) {
    mark_command(command);
    ++p_;
    if (!at_argument()) {
      fail(command, "\\sqrt expects 1 argument");
      return {};
    }
    const std::size_t from = unicode_size_;
    write("√");
    node radicand = parse_group(p_, match_[p_], match_[p_], lex_[p_].first);
    if (failed_)
      return {};
    enclose(radicand, radicand.shape != form::atom);
    if (radicand.constant && radicand.value < 0) {
      fail(radicand.first, radicand.last, "square root of a negative number");
      return {};
    }
    node result = radicand.constant ? constant(std::sqrt(radicand.value), command.first, radicand.last)
                                    : expression(^^{ ::std::sqrt(\(radicand.code)) }, command.first, radicand.last);
    shown_from(result, from);
    result.shape = form::tight;
    value_text(result);
    return result;
  }

  // \left( ... \right): a parenthesized formula.
  consteval node parse_left(const lexeme& command) {
    mark_command(command);
    ++p_;
    if (at_end() || lex_[p_].k != lex::lparen || match_[p_] == none || match_[p_] >= limit_) {
      fail(command, "expected '(' after \\left");
      return {};
    }
    const std::size_t close = match_[p_];
    if (close < p_ + 2 || lex_[close - 1].k != lex::command || lex_[close - 1].text != "right") {
      fail(lex_[close], "expected '\\right' before ')'");
      return {};
    }
    mark_command(lex_[close - 1]);
    return parse_group(p_, close, close - 1, command.first);
  }
};

} // namespace detail
} // namespace tex_lib

// (A default argument: without one, tex!() is refused before the macro runs,
// as "no matching function".)
__macro tex(std::meta::token_sequence ts = ^^{}) {
  namespace mx = std::meta::__x;
  using std::meta::token;
  using std::meta::token_sequence;

  if (ts.empty()) {
    std::constexpr_error_str("tex", "tex! expects a formula");
    return ^^{ 0.0 };
  }
  // At the cursor: after '\' every command and Greek letter is a candidate
  // (the editor filters by what is typed); anywhere else the token is left to
  // C++ completion, as the expression it is. Nothing is reported.
  if (macro_kit::completing(ts)) {
    for (std::size_t i = 0; i < ts.size(); ++i) {
      if (!mx::__is_completion(ts[i]))
        continue;
      if (i == 0 || std::string_view(std::meta::stringize(ts[i - 1])) != "\\")
        return ^^{ \(ts[i]) };
      for (const tex_lib::command& c : tex_lib::commands) {
        const bool snippet = !c.snippet.empty();
        (void)mx::__complete(ts[i], c.name, snippet ? c.snippet : c.name, mx::__completion_kind::keyword, c.detail,
                             c.doc, snippet);
      }
      for (std::string_view g : tex_lib::greek_letters) {
        const std::string doc = "The Greek letter " + std::string(g) + ": the C++ variable " + std::string(g) + ".";
        (void)mx::__complete(ts[i], g, g, mx::__completion_kind::keyword, "Greek letter", doc);
      }
    }
    return ^^{ 0.0 };
  }
  tex_lib::detail::parser parse(ts);
  token_sequence expression = parse.run();
  if (parse.failed()) {
    (void)mx::__recover(parse.recovery());
    return ^^{ 0.0 };
  }
  return ^^{ \(expression) };
}

#endif // TEX_H
