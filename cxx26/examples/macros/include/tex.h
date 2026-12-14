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

// A command (written `\name`) and what the editor shows for it.
struct command {
  std::string_view name, detail, doc;
};

inline constexpr command commands[] = {
    {"frac", "\\frac{a}{b}", "A fraction: the numerator a over the denominator b, each in braces."},
    {"sqrt", "\\sqrt{x}", "The square root of x, in braces."},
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

namespace detail {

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

// A parsed piece of the formula: its code, or its value when it has no
// variable (then `code` is empty until the value is needed as a literal).
struct node {
  bool constant = false;
  double value = 0;
  token_sequence code; // atomic: a variable, a literal or a parenthesized expression
  std::size_t first = 0, last = 0; // the user's tokens it covers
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

  // The node's code, a literal if it has none.
  consteval token_sequence code_of(const node& n) const { return n.constant ? literal(n.value) : n.code; }

  consteval void role_command(const lexeme& command) {
    (void)mx::__role(t_[command.first], t_[command.last], mx::__semantic_token_kind::macro);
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
          role_command(op);
        ++p_;
        if (at_end() || !begins_operand(lex_[p_])) {
          fail(op, "expected an operand after '" + described(op) + "'");
          return {};
        }
      }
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
    node operand = parse_signed();
    if (failed_ || sign.k == lex::plus)
      return operand;
    operand.first = sign.first;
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
      exponent_first = lex_[open].first;
      exponent_last = lex_[close].last;
      p_ = close + 1;
    } else if (lex_[p_].k == lex::number && lex_[p_].integer) {
      exponent = integer_exponent(lex_[p_], false);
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
    return power(base, exponent, exponent_last);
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
      return constant(l.value, l.first, l.last);
    case lex::letter:
      return parse_variable(l.tok, l.first, l.last);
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
    inner.first = first;
    inner.last = lex_[close].last;
    return inner;
  }

  // A variable: the user's token or a made one, with an optional subscript.
  consteval node parse_variable(token name, std::size_t first, std::size_t last) {
    ++p_;
    if (at_end() || lex_[p_].k != lex::under)
      return expression(^^{ static_cast<double>(\(name)) }, first, last);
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
      return expression(^^{ static_cast<double>(\(name)[(\(index))]) }, first, index_last);
    }
    if (!at_end() && lex_[p_].k == lex::letter) {
      index = ^^{ \(lex_[p_].tok) };
      index_last = lex_[p_].last;
      ++p_;
    } else if (!at_end() && lex_[p_].k == lex::number && lex_[p_].integer) {
      index = std::meta::tokenize(static_cast<long long>(lex_[p_].value));
      index_last = lex_[p_].last;
      ++p_;
    } else {
      fail(under, "expected a subscript after '_'");
      return {};
    }
    return expression(^^{ static_cast<double>(\(name)[\(index)]) }, first, index_last);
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
      role_command(command);
      ++p_;
      return constant(std::numbers::pi_v<double>, command.first, command.last);
    }
    if (name == "frac")
      return parse_frac(command);
    if (name == "sqrt")
      return parse_sqrt(command);
    if (name == "left")
      return parse_left(command);
    if (is_greek(name))
      return parse_variable(command.tok, command.first, command.last);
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
    role_command(command);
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
    node numerator = parse_group(numerator_open, first_close, first_close, lex_[numerator_open].first);
    if (failed_)
      return {};
    node denominator = parse_group(p_, match_[p_], match_[p_], lex_[p_].first);
    if (failed_)
      return {};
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
    return result;
  }

  // \sqrt{x}: the square root.
  consteval node parse_sqrt(const lexeme& command) {
    role_command(command);
    ++p_;
    if (!at_argument()) {
      fail(command, "\\sqrt expects 1 argument");
      return {};
    }
    node radicand = parse_group(p_, match_[p_], match_[p_], lex_[p_].first);
    if (failed_)
      return {};
    if (radicand.constant) {
      if (radicand.value < 0) {
        fail(radicand.first, radicand.last, "square root of a negative number");
        return {};
      }
      return constant(std::sqrt(radicand.value), command.first, radicand.last);
    }
    return expression(^^{ ::std::sqrt(\(radicand.code)) }, command.first, radicand.last);
  }

  // \left( ... \right): a parenthesized formula.
  consteval node parse_left(const lexeme& command) {
    role_command(command);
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
    role_command(lex_[close - 1]);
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
      for (const tex_lib::command& c : tex_lib::commands)
        (void)mx::__complete(ts[i], c.name, c.name, mx::__completion_kind::keyword, c.detail, c.doc);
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
