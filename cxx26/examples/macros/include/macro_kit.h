// macro_kit: helpers shared by the expression-macro examples.
//
// Everything is consteval, user code in namespace macro_kit; the only
// fork-specific calls are the mx:: ones (token source locations and the
// completion query).

#ifndef MACRO_KIT_H
#define MACRO_KIT_H

#include <meta>
#include <__meta/token_locations.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace macro_kit {

namespace mx = std::meta::__x;

// The spelling of a token, as written.
consteval std::string spelling(std::meta::token t) {
  return std::string(std::meta::stringize(t));
}

// An identifier or a keyword.
consteval bool is_name(std::meta::token t) {
  auto k = std::meta::token_kind_of(t);
  return k == std::meta::token_kind::identifier ||
         k == std::meta::token_kind::keyword;
}

// Both tokens have a source location, in the same file, and b begins exactly
// where a ends. A token without a location (one a macro synthesized) never
// touches.
consteval bool touching(std::meta::token a, std::meta::token b) {
  std::source_location ea = mx::__token_end(a);
  std::source_location bb = mx::__token_begin(b);
  if (ea.line() == 0 || bb.line() == 0)
    return false;
  return std::string_view(ea.file_name()) == std::string_view(bb.file_name()) &&
         ea.line() == bb.line() && ea.column() == bb.column();
}

// A literal made only of letters and digits: 8, 2x.
consteval bool is_alnum_number(std::meta::token t) {
  if (std::meta::token_kind_of(t) != std::meta::token_kind::literal)
    return false;
  for (char c : spelling(t))
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
      return false;
  return true;
}

// Reads a name at ts[i], joined with any touching '-' and names after it
// (data-id), or numbers made of letters and digits (utf-8, level-2x), into out. Returns the index after the name; when ts[i] is not a
// name, returns i and leaves out empty.
consteval std::size_t read_dashed_name(std::meta::token_sequence ts,
                                       std::size_t i, std::string& out) {
  out.clear();
  if (i >= ts.size() || !is_name(ts[i]))
    return i;
  out = spelling(ts[i]);
  std::size_t j = i + 1;
  while (j + 1 < ts.size() && ts[j] == ^^{ - } && (is_name(ts[j + 1]) || is_alnum_number(ts[j + 1])) &&
         touching(ts[j - 1], ts[j]) && touching(ts[j], ts[j + 1])) {
    out += '-';
    out += spelling(ts[j + 1]);
    j += 2;
  }
  return j;
}

// The optimal-string-alignment distance: Levenshtein, where swapping two
// adjacent characters counts as one edit.
consteval std::size_t edit_distance(std::string_view a, std::string_view b) {
  std::vector<std::vector<std::size_t>> d(a.size() + 1,
                                          std::vector<std::size_t>(b.size() + 1));
  for (std::size_t i = 0; i <= a.size(); ++i)
    d[i][0] = i;
  for (std::size_t j = 0; j <= b.size(); ++j)
    d[0][j] = j;
  for (std::size_t i = 1; i <= a.size(); ++i) {
    for (std::size_t j = 1; j <= b.size(); ++j) {
      std::size_t cost = a[i - 1] == b[j - 1] ? 0 : 1;
      d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + cost});
      if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1])
        d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
    }
  }
  return d[a.size()][b.size()];
}

// The candidate nearest to name, when it is within max(1, name.size() / 3)
// edits; otherwise an empty view. The first of equally near candidates wins.
consteval std::string_view closest(std::string_view name,
                                   std::span<const std::string_view> candidates) {
  std::size_t limit = std::max<std::size_t>(1, name.size() / 3);
  std::string_view best;
  std::size_t best_distance = limit + 1;
  for (std::string_view c : candidates) {
    std::size_t d = edit_distance(name, c);
    if (d < best_distance) {
      best_distance = d;
      best = c;
    }
  }
  return best;
}

// Some token of ts is the one the editor is completing at.
consteval bool completing(std::meta::token_sequence ts) {
  for (std::size_t i = 0; i < ts.size(); ++i)
    if (mx::__is_completion(ts[i]))
      return true;
  return false;
}

namespace detail {

consteval int hex_digit(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}

consteval bool is_digit(char c) { return c >= '0' && c <= '9'; }

} // namespace detail

// The decoded value of a narrow string literal: "..." with the escapes
// \n \t \r \\ \" \' \ooo (octal, 1-3 digits, so \0 too) \xHH, or a raw string R"d(...)d". Anything else
// (including prefixed literals such as u8"" and L"") gives nullopt.
consteval std::optional<std::string> string_value(std::meta::token t) {
  if (std::meta::token_kind_of(t) != std::meta::token_kind::literal)
    return std::nullopt;
  std::string s = spelling(t);
  if (s.size() >= 2 && s[0] == 'R' && s[1] == '"') {
    std::size_t open = s.find('(');
    if (open == std::string::npos)
      return std::nullopt;
    std::string delimiter = s.substr(2, open - 2);
    std::string tail = ")" + delimiter + "\"";
    if (s.size() < open + 1 + tail.size() ||
        s.compare(s.size() - tail.size(), tail.size(), tail) != 0)
      return std::nullopt;
    return s.substr(open + 1, s.size() - tail.size() - (open + 1));
  }
  if (s.size() < 2 || s[0] != '"' || s.back() != '"')
    return std::nullopt;
  std::string out;
  std::size_t end = s.size() - 1; // the closing quote
  for (std::size_t i = 1; i < end; ++i) {
    char c = s[i];
    if (c != '\\') {
      out += c;
      continue;
    }
    if (++i >= end)
      return std::nullopt;
    switch (s[i]) {
    case 'n': out += '\n'; break;
    case 't': out += '\t'; break;
    case 'r': out += '\r'; break;
    case '\\': out += '\\'; break;
    case '"': out += '"'; break;
    case '\'': out += '\''; break;
    case '0': case '1': case '2': case '3':
    case '4': case '5': case '6': case '7': {
      // One to three octal digits, as in C++ (\0 is the one-digit case).
      int value = s[i] - '0';
      for (int n = 1; n < 3 && i + 1 < end && s[i + 1] >= '0' && s[i + 1] <= '7'; ++n)
        value = value * 8 + (s[++i] - '0');
      if (value > 0xff)
        return std::nullopt;
      out += static_cast<char>(value);
      break;
    }
    case 'x': {
      int value = 0;
      std::size_t digits = 0;
      while (i + 1 < end && detail::hex_digit(s[i + 1]) >= 0) {
        value = value * 16 + detail::hex_digit(s[++i]);
        ++digits;
        if (value > 0xff)
          return std::nullopt;
      }
      if (digits == 0)
        return std::nullopt;
      out += static_cast<char>(value);
      break;
    }
    default:
      return std::nullopt;
    }
  }
  return out;
}

// The value of a decimal literal: digits, an optional fraction and an
// optional exponent. A pp-number with anything else in it (4ac, 0x10, 1.5f)
// gives nullopt.
consteval std::optional<double> number_value(std::meta::token t) {
  if (std::meta::token_kind_of(t) != std::meta::token_kind::literal)
    return std::nullopt;
  std::string s = spelling(t);
  std::size_t i = 0;
  unsigned long long mantissa = 0;
  int exponent = 0;     // the value is mantissa * 10^exponent
  bool inexact = false; // digits were dropped from the mantissa
  std::size_t digits = 0;
  auto take = [&](char c, bool fraction) {
    ++digits;
    if (mantissa <= (~0ULL - 9) / 10) {
      mantissa = mantissa * 10 + static_cast<unsigned>(c - '0');
      if (fraction)
        --exponent;
    } else {
      inexact = true;
      if (!fraction)
        ++exponent;
    }
  };
  while (i < s.size() && detail::is_digit(s[i]))
    take(s[i++], false);
  if (i < s.size() && s[i] == '.') {
    ++i;
    while (i < s.size() && detail::is_digit(s[i]))
      take(s[i++], true);
  }
  if (digits == 0)
    return std::nullopt;
  if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
    ++i;
    bool negative = false;
    if (i < s.size() && (s[i] == '+' || s[i] == '-'))
      negative = s[i++] == '-';
    if (i >= s.size() || !detail::is_digit(s[i]))
      return std::nullopt;
    int e = 0;
    while (i < s.size() && detail::is_digit(s[i])) {
      if (e < 10000)
        e = e * 10 + (s[i] - '0');
      ++i;
    }
    exponent += negative ? -e : e;
  }
  if (i != s.size())
    return std::nullopt;
  // m * 10^e is one correctly rounded operation when m < 2^53 and |e| <= 22;
  // otherwise a long double scaling, good to a few ulps.
  int magnitude = exponent < 0 ? -exponent : exponent;
  if (mantissa < (1ULL << 53) && !inexact && magnitude <= 22) {
    double scale = 1;
    for (int k = 0; k < magnitude; ++k)
      scale *= 10;
    double value = static_cast<double>(mantissa);
    return exponent < 0 ? value / scale : value * scale;
  }
  long double wide = static_cast<long double>(mantissa);
  for (int k = 0; k < magnitude && k < 5000; ++k)
    wide = exponent < 0 ? wide / 10 : wide * 10;
  return static_cast<double>(wide);
}

// The value of an integer literal in decimal digits (no fraction, exponent,
// suffix or base prefix); nullopt for anything else or on overflow.
consteval std::optional<long long> integer_value(std::meta::token t) {
  if (std::meta::token_kind_of(t) != std::meta::token_kind::literal)
    return std::nullopt;
  std::string s = spelling(t);
  if (s.empty())
    return std::nullopt;
  long long value = 0;
  for (char c : s) {
    if (!detail::is_digit(c))
      return std::nullopt;
    int d = c - '0';
    if (value > (9223372036854775807LL - d) / 10)
      return std::nullopt;
    value = value * 10 + d;
  }
  return value;
}

// The spelling of a string literal with the given contents.
consteval std::string quote(std::string_view text) {
  std::string out = "\"";
  for (char c : text) {
    switch (c) {
    case '"': out += "\\\""; break;
    case '\\': out += "\\\\"; break;
    case '\n': out += "\\n"; break;
    case '\t': out += "\\t"; break;
    case '\r': out += "\\r"; break;
    default:
      if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) {
        unsigned v = static_cast<unsigned char>(c);
        out += '\\';
        out += static_cast<char>('0' + ((v >> 6) & 7));
        out += static_cast<char>('0' + ((v >> 3) & 7));
        out += static_cast<char>('0' + (v & 7));
      } else {
        out += c;
      }
    }
  }
  out += '"';
  return out;
}

// The decimal digits of n, for a name made by std::meta::id: id("node_",
// digits(k)), a string-like argument (data() and size()). It works around
// spwn02/clang-cxx26#588 (an integer argument of std::meta::id); revert to the
// integer argument when #588 is fixed.
class digits {
public:
  consteval explicit digits(std::size_t n) {
    do {
      d_[--first_] = static_cast<char>('0' + n % 10);
      n /= 10;
    } while (n != 0);
  }
  consteval const char* data() const { return d_ + first_; }
  consteval std::size_t size() const { return sizeof d_ - first_; }

private:
  char d_[std::numeric_limits<std::size_t>::digits10 + 1] = {};
  std::size_t first_ = sizeof d_;
};

} // namespace macro_kit

#endif // MACRO_KIT_H
