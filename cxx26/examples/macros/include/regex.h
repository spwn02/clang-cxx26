// regex!: a pattern string becomes a matcher written as C++ for that pattern.
//
//   auto date = regex!(R"((?<year>\d{4})-(?<month>\d{2})-(?<day>\d{2}))");
//   if (auto m = date.match("2026-12-13"))     // the whole input
//     use(m->year, m->month, m->day, m->whole); // std::string_view each
//   auto found = regex!(R"(\d+)").search("in 2026!");  // the first match
//
// The input is one narrow string literal (a raw one too). The subset is
// ECMAScript's, as libc++'s std::regex reads it, plus named groups:
//   literals  .  [...]  [^...] (with ranges)  \d \w \s \D \W \S  \n \t \r \f \v
//   an escaped metacharacter  ( )  (?<name> )  (?: )  |  * + ? {n} {n,} {n,m}
//   (greedy)  ^ $  \k<name>
// A group is numbered by its '(' whether it is named or not; (?: ) does not
// count. A group keeps the text of its last iteration, and one that did not
// take part is an empty std::string_view. A \k<name> to a group that did not
// take part matches the empty string.
//
// The result is an object of a type made for the invocation, with
//   std::optional<R> match(std::string_view) const   // the whole input
//   std::optional<R> search(std::string_view) const  // the first match
// where R is a struct made for the invocation: `std::string_view whole` and
// one std::string_view per named group, in pattern order. Both work in
// constant evaluation.
//
// The matcher is C++ generated from the pattern, one member function per
// node, in continuation-passing style: a node calls the rest of the pattern
// as `next(index)`, so a failure further on backtracks into an earlier
// choice. A single character repeated is a loop over the input, with no
// recursion; any other repetition recurses once per iteration (a repetition of
// a group over some tens of thousands of characters can exhaust the stack).
// Nothing of the pattern text is looked at when the matcher runs.
//
// Every diagnostic is located at the string literal (the compiler gives no
// position inside one). The one fix-it, for \k<name> naming no group but one
// close to it, replaces the whole string with the corrected pattern (a raw
// string stays raw).

#ifndef REGEX_H
#define REGEX_H

#include <meta>
#include <__meta/token_locations.h>

#include <array>
#include <cstddef>
#include <debugging>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "macro_kit.h"

namespace regex_lib {

// The class tests the generated matchers call.
constexpr bool is_digit(char c) { return c >= '0' && c <= '9'; }
constexpr bool is_word(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}
constexpr bool is_space(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

inline constexpr std::size_t unset = static_cast<std::size_t>(-1);
inline constexpr std::size_t unbounded = static_cast<std::size_t>(-1);

// The rest of the pattern, as the generated code calls it: a reference to a
// callable of one index, valid for the call it is passed to.
class cont {
public:
  template <class F>
    requires(!std::is_same_v<std::remove_cvref_t<F>, cont>)
  constexpr cont(const F& f)
      : object_(&f), call_([](const void* o, std::size_t i) -> bool { return (*static_cast<const F*>(o))(i); }) {}
  constexpr bool operator()(std::size_t i) const { return call_(object_, i); }

private:
  const void* object_;
  bool (*call_)(const void*, std::size_t);
};

// What one attempt to match holds: the input, and for each capture group the
// begin and end of its text (unset when it has none).
template <std::size_t Groups>
struct state {
  std::string_view s;
  std::array<std::size_t, 2 * Groups> cap;

  constexpr explicit state(std::string_view input) : s(input) { cap.fill(unset); }
  constexpr void reset() { cap.fill(unset); }
  // The text of the group with this (zero-based) number; empty when it did not
  // take part.
  constexpr std::string_view group(std::size_t g) const {
    return cap[2 * g] == unset ? std::string_view() : s.substr(cap[2 * g], cap[2 * g + 1] - cap[2 * g]);
  }
};

// The literal text is at index i of s.
constexpr bool starts_with(std::string_view s, std::size_t i, std::string_view literal) {
  return s.size() - i >= literal.size() && s.substr(i, literal.size()) == literal;
}

// A backreference to the group with this (zero-based) number, at index i: the
// index after it, or unset when the input differs. A group that did not take
// part matches the empty string.
template <std::size_t Groups>
constexpr std::size_t backref(const state<Groups>& st, std::size_t g, std::size_t i) {
  const std::string_view text = st.group(g);
  return starts_with(st.s, i, text) ? i + text.size() : unset;
}

// What an invocation that has no pattern to read expands to (so that the code
// that uses it is not an error as well): a matcher that never matches.
struct never_result {
  std::string_view whole;
};
struct never {
  constexpr std::optional<never_result> match(std::string_view) const { return std::nullopt; }
  constexpr std::optional<never_result> search(std::string_view) const { return std::nullopt; }
};

namespace detail {

namespace mx = std::meta::__x;
using std::meta::token;
using std::meta::token_sequence;

// ---------------------------------------------------------- code and text ----

// The generated code: each piece is lexed as it is added (a piece ends at a
// token boundary; the arguments of one add are joined into one piece, so a
// name with a number in it is one token). Writing the code into one big
// string first would cost the evaluator a step per character.
class code {
public:
  template <class... Ts>
  consteval void add(const Ts&... pieces) {
    body_ += std::meta::tokenize(pieces...);
  }
  consteval token_sequence tokens() const { return body_; }

private:
  token_sequence body_;
};

// The text of a small test expression (a character class), which is then one
// token_sequence piece of the code.
class text {
public:
  consteval void add(std::string_view s) { out_ += s; }
  consteval void add(std::size_t n) {
    char digits[20];
    std::size_t count = 0;
    do {
      digits[count++] = static_cast<char>('0' + n % 10);
      n /= 10;
    } while (n != 0);
    while (count != 0)
      out_ += digits[--count];
  }
  consteval const std::string& str() const { return out_; }

private:
  std::string out_;
};

// ---------------------------------------------------------- the pattern ----

enum class kind { lit, cls, bol, eol, backref, seq, alt, group, repeat };

// One node of the parsed pattern. Children are links_[first, first + count).
struct node {
  consteval explicit node(kind of) : k(of) {}

  kind k;
  int ch = 0;                       // lit: the character
  std::size_t src = unset;          // lit: its offset in the pattern, when it is written as itself
  std::string_view test;            // cls: a boolean expression of `c`
  std::size_t first = 0;            // children
  std::size_t count = 0;
  std::size_t min = 0;              // repeat
  std::size_t max = 0;
  std::size_t group = 0;            // group, backref: the capture number (from 1)
  std::size_t lo = 0;               // repeat: the captures made inside it are [lo, hi)
  std::size_t hi = 0;
};

// The parsed pattern: what the generator writes C++ for.
struct program {
  std::vector<node> nodes;
  std::vector<std::size_t> links;
  std::vector<std::string_view> names; // per capture group (zero-based), empty when unnamed
  std::size_t root = 0;
  std::string_view pattern;            // what the offsets are in
};

consteval bool is_name_start(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
consteval bool is_name_char(char c) { return is_name_start(c) || (c >= '0' && c <= '9'); }

// The length of the UTF-8 sequence that starts with byte c (1 for anything
// that is not a lead byte).
consteval std::size_t utf8_length(char c) {
  const unsigned char b = static_cast<unsigned char>(c);
  return b >= 0xf0 ? 4 : b >= 0xe0 ? 3 : b >= 0xc0 ? 2 : 1;
}

// A name that can be a member: an ASCII identifier that is no C++ keyword and
// not reserved.
consteval bool is_member_name(std::string_view name) {
  if (name.empty() || !is_name_start(name[0]))
    return false;
  for (char c : name)
    if (!is_name_char(c))
      return false;
  if (name[0] == '_' && name.size() > 1 && (name[1] == '_' || (name[1] >= 'A' && name[1] <= 'Z')))
    return false;
  return std::meta::token_kind_of(std::meta::tokenize(std::string(name))[0]) == std::meta::token_kind::identifier;
}

// A name for a character in generated code: itself in quotes for a letter or
// digit, else its number.
template <class Sink>
consteval void add_char(Sink& out, int ch) {
  if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) {
    const char quoted[3] = {'\'', static_cast<char>(ch), '\''};
    out.add(std::string_view(quoted, 3));
  } else {
    out.add(static_cast<std::size_t>(ch));
  }
}

// The range of characters [lo, hi] as a test of `c`.
template <class Sink>
consteval void add_range_test(Sink& out, int lo, int hi) {
  if (lo == hi) {
    out.add("c == ");
    add_char(out, lo);
  } else if (lo == 0 && hi == 255) {
    out.add("true");
  } else if (lo == 0) {
    out.add("c <= ");
    add_char(out, hi);
  } else if (hi == 255) {
    out.add("c >= ");
    add_char(out, lo);
  } else {
    out.add("(c >= ");
    add_char(out, lo);
    out.add(" && c <= ");
    add_char(out, hi);
    out.add(")");
  }
}

// The test of `c` for \d \w \s and their complements.
consteval std::string_view class_test(char e) {
  switch (e) {
  case 'd': return "::regex_lib::is_digit(c)";
  case 'D': return "!::regex_lib::is_digit(c)";
  case 'w': return "::regex_lib::is_word(c)";
  case 'W': return "!::regex_lib::is_word(c)";
  case 's': return "::regex_lib::is_space(c)";
  case 'S': return "!::regex_lib::is_space(c)";
  default: return {};
  }
}

// The character an escape stands for outside \d \w \s \k: an escaped
// metacharacter or one of \n \t \r \f \v; -1 for any other.
consteval int escaped_char(char e) {
  switch (e) {
  case 'n': return '\n';
  case 't': return '\t';
  case 'r': return '\r';
  case 'f': return '\f';
  case 'v': return '\v';
  case '\\': case '^': case '$': case '.': case '*': case '+': case '?': case '(': case ')':
  case '[': case ']': case '{': case '}': case '|': case '/': case '-':
    return static_cast<unsigned char>(e);
  default:
    return -1;
  }
}

// The parse of one pattern into a program. A syntax error is reported once,
// at the string token, and ends the parse; the errors about names (a duplicate,
// a \k<name> that names nothing) are all reported.
class parser {
public:
  consteval parser(std::string_view pattern, token at, bool completing)
      : p_(pattern), at_(at), completing_(completing) {}

  consteval program parse() {
    prog_.pattern = p_;
    const std::size_t root = parse_alt();
    if (!abort_ && pos_ < p_.size())
      syntax_error("unbalanced ')' in pattern"); // (only a ')' stops the top level)
    resolve_refs();
    if (failed_) {
      // A matcher that never matches, with the groups read so far.
      prog_.nodes.clear();
      prog_.links.clear();
      prog_.nodes.push_back(node{kind::alt});
      prog_.root = 0;
    } else {
      prog_.root = root;
    }
    return std::move(prog_);
  }

private:
  // A \k<name>: the backref node it made, and where its name is.
  struct reference {
    std::size_t node;
    std::string_view name;
    std::size_t offset;
    std::string_view replacement; // the nearest group's name, if any
  };

  std::string_view p_;
  token at_;
  bool completing_;
  std::size_t pos_ = 0;
  bool abort_ = false;
  bool failed_ = false;
  bool fixed_ = false; // the fix-it has been attached to an error
  program prog_;
  std::vector<reference> refs_;

  // ---------------------------------------------------------- diagnostics ----

  consteval void report(std::string message, mx::__diagnostic_fixit fix = {}) {
    failed_ = true;
    if (!completing_)
      (void)mx::__error(at_, message, fix);
  }

  consteval void syntax_error(std::string message) {
    if (!abort_)
      report(std::move(message));
    abort_ = true;
  }

  // ------------------------------------------------------------- building ----

  consteval std::size_t add_node(node n) {
    prog_.nodes.push_back(n);
    return prog_.nodes.size() - 1;
  }

  consteval std::size_t add_node_with(node n, const std::vector<std::size_t>& kids) {
    n.first = prog_.links.size();
    n.count = kids.size();
    for (std::size_t kid : kids)
      prog_.links.push_back(kid);
    return add_node(n);
  }

  consteval std::size_t literal(int ch, std::size_t src = unset) {
    node n{kind::lit};
    n.ch = ch;
    n.src = src;
    return add_node(n);
  }

  consteval std::size_t class_node(std::string_view test) {
    node n{kind::cls};
    n.test = test;
    return add_node(n);
  }

  consteval bool at_end() const { return pos_ >= p_.size(); }

  // -------------------------------------------------------------- grammar ----

  // alt := seq ('|' seq)*
  consteval std::size_t parse_alt() {
    std::vector<std::size_t> branches;
    branches.push_back(parse_seq());
    while (!abort_ && !at_end() && p_[pos_] == '|') {
      ++pos_;
      branches.push_back(parse_seq());
    }
    if (branches.size() == 1)
      return branches[0];
    return add_node_with(node{kind::alt}, branches);
  }

  // seq := term*, up to a '|' or ')'
  consteval std::size_t parse_seq() {
    std::vector<std::size_t> items;
    while (!abort_ && !at_end() && p_[pos_] != '|' && p_[pos_] != ')')
      items.push_back(parse_term());
    return add_node_with(node{kind::seq}, items);
  }

  // term := atom quantifier?
  consteval std::size_t parse_term() {
    const std::size_t groups_before = prog_.names.size();
    const char c = p_[pos_];
    std::size_t atom = 0;
    bool quantifiable = true;
    switch (c) {
    case '(':
      atom = parse_group();
      break;
    case '[':
      atom = parse_class();
      break;
    case '.':
      ++pos_;
      atom = class_node("c != 10 && c != 13");
      break;
    case '^':
    case '$':
      ++pos_;
      atom = add_node(node{c == '^' ? kind::bol : kind::eol});
      quantifiable = false;
      break;
    case '\\':
      atom = parse_escape();
      break;
    case '*':
    case '+':
    case '?':
      syntax_error(std::string("nothing to repeat before '") + c + "'");
      return 0;
    case '{': {
      std::size_t min = 0, max = 0, length = 0;
      if (read_brace(min, max, length))
        syntax_error("nothing to repeat before '{'");
      else if (!abort_)
        syntax_error("'{' does not start a repeat; write '\\{' for a literal brace");
      return 0;
    }
    default:
      ++pos_;
      atom = literal(static_cast<unsigned char>(c), pos_ - 1);
      break;
    }
    if (abort_)
      return atom;
    return parse_quantifier(atom, quantifiable, groups_before);
  }

  // The number of decimal digits at q: advances q past them and gives their
  // value (saturating).
  consteval std::size_t read_number(std::size_t& q) const {
    std::size_t value = 0;
    while (q < p_.size() && p_[q] >= '0' && p_[q] <= '9') {
      value = value > 100000 ? value : value * 10 + (p_[q] - '0');
      ++q;
    }
    return value;
  }

  // Reads {n}, {n,} or {n,m} at pos_ without consuming it: false when pos_ is
  // not one (and so the brace is not a repeat). A count that is too large or
  // out of order is reported and ends the parse (the result is then true).
  consteval bool read_brace(std::size_t& min, std::size_t& max, std::size_t& length) {
    std::size_t q = pos_ + 1;
    const std::size_t min_at = q;
    min = read_number(q);
    if (q == min_at)
      return false;
    const std::size_t min_end = q;
    max = min;
    std::size_t max_at = q, max_end = q;
    bool open_ended = false;
    if (q < p_.size() && p_[q] == ',') {
      max_at = ++q;
      max = read_number(q);
      max_end = q;
      open_ended = q == max_at;
      if (open_ended)
        max = unbounded;
    }
    if (q >= p_.size() || p_[q] != '}')
      return false;
    length = q + 1 - pos_;
    if (min > 65535)
      syntax_error("repeat count " + std::string(p_.substr(min_at, min_end - min_at)) + " is too large");
    else if (!open_ended && max > 65535)
      syntax_error("repeat count " + std::string(p_.substr(max_at, max_end - max_at)) + " is too large");
    else if (!open_ended && max < min)
      syntax_error("repeat count " + std::string(p_.substr(pos_, length)) + " is out of order");
    return true;
  }

  // quantifier := ('*' | '+' | '?' | '{n}' | '{n,}' | '{n,m}')
  consteval std::size_t parse_quantifier(std::size_t atom, bool quantifiable, std::size_t groups_before) {
    if (at_end())
      return atom;
    std::size_t min = 0, max = 0;
    std::size_t length = 1;
    const char c = p_[pos_];
    if (c == '*') {
      min = 0;
      max = unbounded;
    } else if (c == '+') {
      min = 1;
      max = unbounded;
    } else if (c == '?') {
      min = 0;
      max = 1;
    } else if (c == '{') {
      if (!read_brace(min, max, length) || abort_)
        return atom; // (not a repeat: parse_term reports a stray '{'; or already reported)
    } else {
      return atom;
    }
    if (!quantifiable) {
      syntax_error(std::string("nothing to repeat before '") + c + "'");
      return atom;
    }
    pos_ += length;
    if (!at_end() && p_[pos_] == '?') {
      syntax_error("lazy quantifiers are not supported");
      return atom;
    }
    node n{kind::repeat};
    n.min = min;
    n.max = max;
    n.lo = groups_before;
    n.hi = prog_.names.size();
    return add_node_with(n, {atom});
  }

  // group := '(' ('?:' | '?<name>')? alt ')'
  consteval std::size_t parse_group() {
    ++pos_; // '('
    bool capture = true;
    bool named = false;
    std::string_view name;
    if (!at_end() && p_[pos_] == '?') {
      const char next = pos_ + 1 < p_.size() ? p_[pos_ + 1] : '\0';
      const char after = pos_ + 2 < p_.size() ? p_[pos_ + 2] : '\0';
      if (next == ':') {
        capture = false;
        pos_ += 2;
      } else if (next == '<' && after != '=' && after != '!') {
        named = true;
        const std::size_t close = p_.find('>', pos_ + 2);
        if (close == std::string_view::npos) {
          syntax_error("unterminated group name in pattern");
          return 0;
        }
        name = p_.substr(pos_ + 2, close - (pos_ + 2));
        pos_ = close + 1;
      } else if (next == '=' || next == '!' || next == '<') {
        syntax_error("lookahead and lookbehind are not supported");
        return 0;
      } else {
        syntax_error("unknown group syntax '(?" + std::string(next == '\0' ? std::string_view() : p_.substr(pos_ + 1, utf8_length(next))) + "'");
        return 0;
      }
    }
    std::size_t number = 0;
    if (capture) {
      number = prog_.names.size() + 1;
      prog_.names.push_back(std::string_view());
      if (named)
        register_name(name, number);
    }
    const std::size_t inner = parse_alt();
    if (abort_)
      return inner;
    if (at_end()) {
      syntax_error("unbalanced '(' in pattern");
      return inner;
    }
    ++pos_; // ')'
    if (!capture)
      return inner;
    node n{kind::group};
    n.group = number;
    return add_node_with(n, {inner});
  }

  // Records the name of group number (from 1), or reports why it cannot be.
  consteval void register_name(std::string_view name, std::size_t number) {
    if (!is_member_name(name)) {
      report("invalid group name '" + std::string(name) + "'");
      return;
    }
    if (name == "whole") {
      report("group name 'whole' is reserved for the whole match");
      return;
    }
    for (std::string_view other : prog_.names) {
      if (other == name) {
        report("duplicate group name '" + std::string(name) + "'");
        return;
      }
    }
    prog_.names[number - 1] = name;
  }

  // escape := '\' (class escape | escaped character | 'k<' name '>')
  consteval std::size_t parse_escape() {
    if (pos_ + 1 >= p_.size()) {
      syntax_error("trailing '\\' in pattern");
      return 0;
    }
    const char e = p_[pos_ + 1];
    if (const std::string_view test = class_test(e); !test.empty()) {
      pos_ += 2;
      return class_node(test);
    }
    if (e == 'k') {
      const std::size_t open = pos_ + 2;
      const std::size_t close = open < p_.size() && p_[open] == '<' ? p_.find('>', open) : std::string_view::npos;
      if (close == std::string_view::npos) {
        syntax_error("expected '<name>' after '\\k'");
        return 0;
      }
      node n{kind::backref};
      const std::size_t index = add_node(n);
      refs_.push_back({index, p_.substr(open + 1, close - open - 1), open + 1, {}});
      pos_ = close + 1;
      return index;
    }
    if (const int ch = escaped_char(e); ch >= 0) {
      pos_ += 2;
      return literal(ch);
    }
    unknown_escape(e);
    return 0;
  }

  consteval void unknown_escape(char e) {
    syntax_error("unknown escape '\\" + std::string(p_.substr(pos_ + 1, utf8_length(e))) + "'");
  }

  // class := '[' '^'? (char | char '-' char | class escape)* ']'
  consteval std::size_t parse_class() {
    ++pos_; // '['
    bool negated = false;
    if (!at_end() && p_[pos_] == '^') {
      negated = true;
      ++pos_;
    }
    text test;
    bool any = false;
    const auto term = [&](auto&& write) {
      if (any)
        test.add(" || ");
      any = true;
      write();
    };
    while (!abort_) {
      if (at_end()) {
        syntax_error("unterminated character class in pattern");
        return 0;
      }
      if (p_[pos_] == ']') {
        ++pos_;
        break;
      }
      // One member: a class escape, or a character that may start a range.
      int lo = -1;
      if (p_[pos_] == '\\') {
        if (pos_ + 1 >= p_.size()) {
          syntax_error("unterminated character class in pattern");
          return 0;
        }
        const char e = p_[pos_ + 1];
        if (const std::string_view escape = class_test(e); !escape.empty()) {
          pos_ += 2;
          term([&] { test.add(escape); });
          continue;
        }
        lo = escaped_char(e);
        if (lo < 0) {
          unknown_escape(e);
          return 0;
        }
        pos_ += 2;
      } else {
        lo = static_cast<unsigned char>(p_[pos_++]);
      }
      int hi = lo;
      // A '-' makes a range unless it ends the class.
      if (pos_ + 1 < p_.size() && p_[pos_] == '-' && p_[pos_ + 1] != ']') {
        const std::size_t range_at = pos_ - 1;
        ++pos_;
        if (p_[pos_] == '\\') {
          if (pos_ + 1 >= p_.size()) {
            syntax_error("unterminated character class in pattern");
            return 0;
          }
          const char e = p_[pos_ + 1];
          hi = class_test(e).empty() ? escaped_char(e) : -2;
          if (hi == -1) {
            unknown_escape(e);
            return 0;
          }
          if (hi == -2) { // [a-\d]: the '-' is a character, as in ECMAScript
            term([&] { add_range_test(test, lo, lo); });
            term([&] { add_range_test(test, '-', '-'); });
            continue;
          }
          pos_ += 2;
        } else {
          hi = static_cast<unsigned char>(p_[pos_++]);
        }
        if (hi < lo) {
          syntax_error("range '" + std::string(p_.substr(range_at, pos_ - range_at)) + "' is out of order in character class");
          return 0;
        }
      }
      term([&] { add_range_test(test, lo, hi); });
    }
    if (abort_)
      return 0;
    text wrapped;
    if (!any) {
      wrapped.add(negated ? "true" : "false");
    } else if (negated) {
      wrapped.add("!(");
      wrapped.add(test.str());
      wrapped.add(")");
    } else {
      wrapped.add(test.str());
    }
    return class_node(std::define_static_string(wrapped.str()));
  }

  // --------------------------------------------------------------- names ----

  // Gives each \k<name> the number of its group, or reports that none has it,
  // with the nearest name when there is one.
  consteval void resolve_refs() {
    std::vector<std::string_view> candidates;
    for (std::string_view n : prog_.names)
      if (!n.empty())
        candidates.push_back(n);
    for (reference& ref : refs_) {
      std::size_t found = 0;
      for (std::size_t g = 0; g < prog_.names.size() && found == 0; ++g)
        if (prog_.names[g] == ref.name)
          found = g + 1;
      if (found != 0) {
        prog_.nodes[ref.node].group = found;
        continue;
      }
      ref.replacement = macro_kit::closest(ref.name, candidates);
    }
    for (const reference& ref : refs_) {
      if (prog_.nodes[ref.node].group != 0)
        continue;
      std::string message = "unknown group name '" + std::string(ref.name) + "'";
      mx::__diagnostic_fixit fix{};
      if (!ref.replacement.empty()) {
        message += "; did you mean '" + std::string(ref.replacement) + "'?";
        if (!fixed_) {
          fixed_ = true;
          fix = fix_for_corrected();
        }
      }
      report(message, fix);
    }
  }

  // The pattern with each unknown name that has a near group replaced by it.
  consteval std::string corrected() const {
    std::string out(p_);
    for (std::size_t k = refs_.size(); k-- > 0;)
      if (!refs_[k].replacement.empty())
        out.replace(refs_[k].offset, refs_[k].name.size(), refs_[k].replacement);
    return out;
  }

  // The fix-it: the whole string with every near name corrected.
  consteval mx::__diagnostic_fixit fix_for_corrected() const {
    const std::string fixed = respell(corrected());
    return mx::__replace(at_, at_, std::define_static_string(fixed));
  }

  // The spelling of a string literal with this value, like the invocation's
  // (a raw string stays raw).
  consteval std::string respell(const std::string& value) const {
    const std::string spelled = macro_kit::spelling(at_);
    if (spelled.size() >= 2 && spelled[0] == 'R') {
      const std::size_t open = spelled.find('(');
      return spelled.substr(0, open + 1) + value + ")" + spelled.substr(2, open - 2) + "\"";
    }
    return macro_kit::quote(value);
  }
};

// ----------------------------------------------------------- the matcher ----

// Writes the C++ of a program: a struct with one member function per node
// that needs one. A sequence item that cannot fail in more than one way (a
// character, a class, an anchor, a backreference, a repeated single character)
// is written inline in its sequence; a group, an alternation, a nested
// sequence and any other repetition are a member function each, called with
// the rest of the sequence as the continuation. Every piece of code ends at a
// token boundary, and a name with numbers in it (n12_3) is one piece.
class generator {
public:
  consteval explicit generator(const program& prog)
      : nodes_(prog.nodes), links_(prog.links), prog_(prog), need_(prog.nodes.size(), 0) {}

  consteval token_sequence matcher() {
    mark(prog_.root, true);
    out_.add("struct regex_matcher { using state = ::regex_lib::state<", prog_.names.size(),
             ">; using cont = ::regex_lib::cont;");
    for (std::size_t n = 0; n < nodes_.size(); ++n)
      if (need_[n])
        emit(n);
    emit_result();
    emit_entry_points();
    out_.add("};");
    return out_.tokens();
  }

private:
  const std::vector<node>& nodes_;
  const std::vector<std::size_t>& links_;
  const program& prog_;
  std::vector<char> need_; // the node is a member function
  code out_;

  consteval std::size_t child(const node& n, std::size_t k) const { return links_[n.first + k]; }

  consteval bool atomic(const node& n) const { return n.k == kind::lit || n.k == kind::cls; }

  // A sequence item written inline.
  consteval bool inline_item(const node& n) const {
    switch (n.k) {
    case kind::lit: case kind::cls: case kind::bol: case kind::eol: case kind::backref:
      return true;
    case kind::repeat:
      return atomic(nodes_[child(n, 0)]);
    default:
      return false;
    }
  }

  // Marks the nodes that are member functions, from node n (a function itself
  // when as_function).
  consteval void mark(std::size_t n, bool as_function) {
    const node& nd = nodes_[n];
    if (as_function)
      need_[n] = 1;
    switch (nd.k) {
    case kind::seq:
      for (std::size_t k = 0; k < nd.count; ++k)
        if (!inline_item(nodes_[child(nd, k)]))
          mark(child(nd, k), true);
      break;
    case kind::alt:
      for (std::size_t k = 0; k < nd.count; ++k)
        mark(child(nd, k), true);
      break;
    case kind::group:
      mark(child(nd, 0), true);
      break;
    case kind::repeat:
      if (!atomic(nodes_[child(nd, 0)]))
        mark(child(nd, 0), true);
      break;
    default:
      break;
    }
  }

  // ------------------------------------------------------------- pieces ----

  // `bool nN(...) const {`, or nN_k for the member function that goes on from
  // item k of a sequence.
  consteval void begin(std::size_t n, std::size_t segment = 0) {
    if (segment == 0)
      out_.add("constexpr bool n", n, "(");
    else
      out_.add("constexpr bool n", n, "_", segment, "(");
    out_.add("[[maybe_unused]] state& st, [[maybe_unused]] std::size_t i, [[maybe_unused]] cont next) const {");
  }

  // The call that goes on after item `after - 1` of the sequence n (of `count`
  // items), at the index spelled `at`: the continuation itself after the last.
  consteval void call_rest(std::size_t n, std::size_t after, std::size_t count, std::string_view at) {
    if (after == count)
      out_.add("next(", at, ")");
    else
      out_.add("n", n, "_", after, "(st, ", at, ", next)");
  }

  // The test of the character `c` that a lit or cls node makes.
  consteval void add_test(const node& n) {
    if (n.k == kind::lit) {
      out_.add("c == ");
      add_char(out_, n.ch);
    } else {
      out_.add(n.test);
    }
  }

  // ---------------------------------------------------------- the nodes ----

  consteval void emit(std::size_t n) {
    switch (nodes_[n].k) {
    case kind::seq: emit_seq(n); break;
    case kind::alt: emit_alt(n); break;
    case kind::group: emit_group(n); break;
    case kind::repeat: emit_repeat(n); break;
    case kind::backref: emit_backref(n); break;
    default: break;
    }
  }

  consteval void emit_alt(std::size_t n) {
    const node& nd = nodes_[n];
    begin(n);
    out_.add("return");
    if (nd.count == 0)
      out_.add("false");
    for (std::size_t k = 0; k < nd.count; ++k) {
      if (k != 0)
        out_.add("||");
      out_.add("n", child(nd, k), "(st, i, next)");
    }
    out_.add("; }");
  }

  // A capture group: the inner pattern, then the text is recorded and the rest
  // is tried; when the rest fails, the previous capture is put back.
  consteval void emit_group(std::size_t n) {
    const node& nd = nodes_[n];
    const std::size_t b = 2 * (nd.group - 1);
    const std::size_t e = b + 1;
    begin(n);
    out_.add("return n", child(nd, 0), "(st, i, [&](std::size_t j) -> bool {");
    out_.add("const std::size_t b = st.cap[", b, "], e = st.cap[", e, "];");
    out_.add("st.cap[", b, "] = i; st.cap[", e, "] = j;");
    out_.add("if (next(j)) return true;");
    out_.add("st.cap[", b, "] = b; st.cap[", e, "] = e;");
    out_.add("return false; }); }");
  }

  consteval void emit_backref(std::size_t n) {
    begin(n);
    out_.add("i = ::regex_lib::backref(st, ", nodes_[n].group - 1, ", i);");
    out_.add("return i != ::regex_lib::unset && next(i); }");
  }

  // A repetition of anything but a single character: one more iteration of
  // the child while the count allows, then the rest. An iteration that matches
  // the empty string, once the minimum is reached, fails (so a loop over an
  // empty match ends). The captures made inside are cleared at the start of an
  // iteration and put back when it fails.
  consteval void emit_repeat(std::size_t n) {
    const node& nd = nodes_[n];
    begin(n);
    out_.add("return n", n, "_1(st, i, 0, next); }");
    out_.add("constexpr bool n", n, "_1([[maybe_unused]] state& st, std::size_t i, "
             "[[maybe_unused]] std::size_t count, cont next) const {");
    const bool bounded = nd.max != unbounded;
    const bool captures = nd.hi > nd.lo;
    if (bounded)
      out_.add("if (count < ", nd.max, "u) {");
    else
      out_.add("{");
    if (captures)
      out_.add("const auto saved = st.cap;"
               " for (std::size_t k = ", 2 * nd.lo, "; k < ", 2 * nd.hi, "; ++k) st.cap[k] = ::regex_lib::unset;");
    out_.add("if (n", child(nd, 0), "(st, i, [&](std::size_t j) -> bool {");
    if (nd.min != 0)
      out_.add("if (j == i && count >= ", nd.min, "u) return false;");
    else
      out_.add("if (j == i) return false;");
    out_.add("return n", n, "_1(st, j, count + 1, next); })) return true;");
    if (captures)
      out_.add("st.cap = saved;");
    out_.add("}");
    if (nd.min != 0)
      out_.add("return count >= ", nd.min, "u && next(i); }");
    else
      out_.add("return next(i); }");
  }

  // A sequence: the inline items are written one after another, and each item
  // that is a call ends the member function, whose rest is a member function
  // of its own (nN_k starts at item k).
  consteval void emit_seq(std::size_t n) {
    const node& nd = nodes_[n];
    begin(n);
    for (std::size_t x = 0; x < nd.count;) {
      const node& it = nodes_[child(nd, x)];
      if (it.k == kind::lit) {
        x = emit_literal_run(nd, x);
      } else if (it.k == kind::cls) {
        out_.add("if (i >= st.s.size()) return false;"
                 " { [[maybe_unused]] const unsigned char c = st.s[i]; if (!(");
        add_test(it);
        out_.add(")) return false; } ++i;");
        ++x;
      } else if (it.k == kind::bol) {
        out_.add("if (i != 0) return false;");
        ++x;
      } else if (it.k == kind::eol) {
        out_.add("if (i != st.s.size()) return false;");
        ++x;
      } else if (it.k == kind::backref) {
        out_.add("i = ::regex_lib::backref(st, ", it.group - 1, ", i);"
                 " if (i == ::regex_lib::unset) return false;");
        ++x;
      } else {
        // An item that ends this member function: a repeated character (a
        // loop, then the rest) or a call with the rest as its continuation.
        if (it.k == kind::repeat && atomic(nodes_[child(it, 0)])) {
          emit_character_loop(n, x, it, nodes_[child(it, 0)]);
        } else {
          out_.add("return n", child(nd, x), "(st, i, [&](std::size_t j) -> bool { return");
          call_rest(n, x + 1, nd.count, "j");
          out_.add("; }); }");
        }
        ++x;
        if (x == nd.count)
          return;
        begin(n, x);
      }
    }
    out_.add("return next(i); }");
  }

  // The characters of the literal items from x on, up to the first other item,
  // are one comparison. Returns the index of that item.
  consteval std::size_t emit_literal_run(const node& seq, std::size_t x) {
    std::size_t y = x;
    bool in_pattern = true; // the run is a piece of the pattern text as written
    while (y < seq.count && nodes_[child(seq, y)].k == kind::lit) {
      const node& c = nodes_[child(seq, y)];
      in_pattern = in_pattern && c.src != unset && c.src == nodes_[child(seq, x)].src + (y - x);
      ++y;
    }
    std::string built;
    std::string_view run;
    bool plain = true; // no character that a string literal spells with an escape
    if (in_pattern) {
      run = prog_.pattern.substr(nodes_[child(seq, x)].src, y - x);
    } else {
      for (std::size_t k = x; k < y; ++k)
        built += static_cast<char>(nodes_[child(seq, k)].ch);
      run = built;
    }
    for (char c : run)
      plain = plain && c != '"' && c != '\\' && static_cast<unsigned char>(c) >= 0x20 && c != 0x7f;
    out_.add("if (!::regex_lib::starts_with(st.s, i,");
    if (plain)
      out_.add("\"", run, "\"");
    else
      out_.add(macro_kit::quote(run));
    out_.add(")) return false; i += ", y - x, ";");
    return y;
  }

  // `c*` and its like, for one character c: count the characters that match,
  // up to the maximum, then try the rest from the longest run down to the
  // minimum. Ends the member function.
  consteval void emit_character_loop(std::size_t n, std::size_t x, const node& rep, const node& atom) {
    out_.add("std::size_t end = i; while (");
    if (rep.max != unbounded)
      out_.add("end - i < ", rep.max, "u &&");
    out_.add("end < st.s.size()) { [[maybe_unused]] const unsigned char c = st.s[end]; if (!(");
    add_test(atom);
    out_.add(")) break; ++end; }");
    if (rep.min != 0)
      out_.add("if (end - i < ", rep.min, "u) return false;");
    out_.add("for (;;) { if (");
    call_rest(n, x + 1, nodes_[n].count, "end");
    out_.add(") return true; if (end - i == ", rep.min, "u) return false; --end; } }");
  }

  // --------------------------------------------------------- the entries ----

  consteval void emit_result() {
    out_.add("constexpr regex_result result(const state& st, std::size_t b, std::size_t e) const {"
             " regex_result r{}; r.whole = st.s.substr(b, e - b);");
    for (std::size_t g = 0; g < prog_.names.size(); ++g)
      if (!prog_.names[g].empty())
        out_.add("r.", prog_.names[g], " = st.group(", g, ");");
    out_.add("return r; }");
  }

  consteval void emit_entry_points() {
    out_.add("constexpr ::std::optional<regex_result> match(::std::string_view s) const { state st(s);"
             " if (!n", prog_.root, "(st, 0, [&](std::size_t j) -> bool { return j == s.size(); }))"
             " return ::std::nullopt; return result(st, 0, s.size()); }");
    out_.add("constexpr ::std::optional<regex_result> search(::std::string_view s) const { state st(s);"
             " for (std::size_t b = 0; b <= s.size(); ++b) { st.reset(); std::size_t end = 0;"
             " if (n", prog_.root, "(st, b, [&](std::size_t j) -> bool { end = j; return true; }))"
             " return result(st, b, end); } return ::std::nullopt; }");
  }
};

// ---------------------------------------------------------- the expansion ----

// The code for a program: a block that declares the result struct (whole, and
// a string_view per named group, whose names are made by std::meta::id) and the
// matcher, and gives the matcher.
consteval token_sequence expansion_of(const program& prog) {
  token_sequence members;
  for (std::string_view name : prog.names) {
    if (name.empty())
      continue;
    const token member = std::meta::id(std::string(name));
    members += ^^{ ::std::string_view \(member); };
  }
  const token_sequence matcher = generator(prog).matcher();
  return ^^{ do {
    struct regex_result {
      ::std::string_view whole;
      \(members)
    };
    \(matcher)
    do_return regex_matcher{};
  } };
}

consteval token_sequence compile(token_sequence ts) {
  const token at = ts[0];
  const std::optional<std::string> value = macro_kit::string_value(at);
  // The editor completing inside a string literal cuts the literal short at
  // the cursor, so that it has no closing quote: an unfinished input, not an
  // error.
  const std::string spelled = macro_kit::spelling(at);
  const bool cut = !value && (spelled.starts_with('"') || spelled.starts_with("R\"")) && !spelled.ends_with('"');
  const bool completing = macro_kit::completing(ts) || cut;
  if (!value) {
    if (!completing)
      (void)mx::__error(at, "regex! expects a pattern string");
    return ^^{ ::regex_lib::never{} };
  }
  (void)mx::__role(at, mx::__semantic_token_kind::regexp);
  parser parse(*value, at, completing);
  program prog = parse.parse();
  if (ts.size() > 1 && !completing)
    (void)mx::__error(ts[1], "unexpected tokens after the pattern string");
  return expansion_of(prog);
}

} // namespace detail
} // namespace regex_lib

// (A default argument: without one, regex!() is refused before the macro runs,
// as "no matching function".)
__macro regex(std::meta::token_sequence ts = ^^{}) {
  if (ts.empty()) {
    std::constexpr_error_str("regex", "regex! expects a pattern string");
    return ^^{ ::regex_lib::never{} };
  }
  return regex_lib::detail::compile(ts);
}

#endif // REGEX_H
