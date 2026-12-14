// grammar!: a PEG written as tokens becomes a parser for it, one C++ struct
// and one parse function per rule.
//
//   grammar!(calc {
//     expr   = term (("+" / "-") term)*;
//     term   = factor (("*" / "/") factor)*;
//     factor = number / "(" expr ")";
//     number = ['0'-'9']+;
//   });
//
//   auto t = calc::parse_expr("1+2*3");   // std::optional<calc::expr>
//   t->text                               // "1+2*3"
//   std::get<1>(t->value).size()          // 1: the one `+ term`
//
// The notation: a rule is `name = expression;` and the first rule is the
// start rule. An expression is built from
//
//   "text"        a string literal: exactly those bytes
//   ['0'-'9']     one character in a range; ['+' '-'] one character of a set;
//                 ranges and single characters may be mixed in one [...]
//   name          a reference to a rule
//   a b           a sequence
//   a / b         an ordered choice: the first alternative that matches wins
//   a* a+ a?      zero or more, one or more, zero or one, greedy
//   ( a )         grouping
//
// There is no implicit whitespace, and no backtracking into `*`, `+` or `?`
// (PEG semantics).
//
// For namespace `ns` the macro defines, per rule R, a struct and a function
//
//   struct R { <T> value; std::string_view text; ... };
//   auto parse_R(std::string_view) -> std::optional<R>;
//
// parse_R returns a value only if all of its argument is consumed; `text` is
// the substring the rule matched; <T> follows the expression: a sequence is a
// std::tuple of its parts (one part is that part itself), a choice a
// std::variant (the index tells which alternative matched), `*` and `+` a
// std::vector, `?` a std::optional, a literal or a class a std::string_view,
// and a reference to rule Q is Q itself or, when Q can reach the rule that
// refers to it (the reference closes a cycle, or is the rule itself), a
// std::unique_ptr<Q>. The structs are emitted so that every rule held by
// value is complete before its holder.
//
// The parser is C++ written for this grammar: each node of each rule is one
// small member function template of its struct (parse_node_<n>), the rule
// itself is the member parse_at; the grammar is not interpreted. Nothing but
// the rule structs and the parse_<rule> functions is named in `ns`: the rule
// names in the structs are the user's own tokens (each used once, so
// go-to-definition and rename work through the expansion). A rule must not be
// named value, text, parse_at, parse_self, or parse_node_<n>, nor so that
// parse_<rule> is another rule.
//
// Errors are reported at the user's tokens: a rule that is not defined (with
// the nearest rule name as a fix-it), a rule defined twice, a missing '=',
// and left recursion (a rule that reaches itself without consuming input,
// with a note for each rule it goes through); a rule that cannot be reached
// from the start rule is a warning. After an error the namespace is still
// defined, from the rules defined in the input, so the code that uses it
// reports nothing more. While the editor is completing, nothing is
// reported and the rule names that would not make the use at the cursor left
// recursive are offered. With the cursor on a rule name being used, the
// expansion is empty: the cursor is inside the grammar, where no C++ piece
// contains the completion token, so the candidates come from the macro alone.

#ifndef GRAMMAR_H
#define GRAMMAR_H

#include <meta>
#include <__meta/token_locations.h>

#include <cstddef>
#include <debugging>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "macro_kit.h"

// The analysis of a grammar at macro time. Nothing of this namespace appears
// in an expansion.
namespace grammar_lib {

namespace mx = std::meta::__x;
using std::meta::token;
using std::meta::token_sequence;

inline constexpr std::size_t none = static_cast<std::size_t>(-1);

// A growable array. The macro runs in the constant evaluator, which charges a
// step for every operation of a library container (a push_back of std::vector
// costs ~100); a raw array costs a few, so the analysis of a large grammar
// stays within the default limit of constexpr steps.
template <class T>
class buf {
public:
  consteval buf() = default;
  // n value-initialized elements (zero for a number).
  consteval explicit buf(std::size_t n) : p_(n ? new T[n]() : nullptr), n_(n), c_(n) {}
  // n copies of fill (for a type that can be copied).
  consteval buf(std::size_t n, const T& fill) : p_(n ? new T[n]() : nullptr), n_(n), c_(n) {
    for (std::size_t i = 0; i < n; ++i)
      p_[i] = fill;
  }
  consteval buf(buf&& o) : p_(o.p_), n_(o.n_), c_(o.c_) {
    o.p_ = nullptr;
    o.n_ = o.c_ = 0;
  }
  consteval buf& operator=(buf&& o) {
    if (this != &o) {
      delete[] p_;
      p_ = o.p_;
      n_ = o.n_;
      c_ = o.c_;
      o.p_ = nullptr;
      o.n_ = o.c_ = 0;
    }
    return *this;
  }
  constexpr ~buf() { delete[] p_; }

  consteval void push_back(T x) {
    if (n_ == c_) {
      const std::size_t c = c_ ? c_ * 2 : 4;
      T* grown = new T[c]();
      for (std::size_t i = 0; i < n_; ++i)
        grown[i] = static_cast<T&&>(p_[i]);
      delete[] p_;
      p_ = grown;
      c_ = c;
    }
    p_[n_++] = static_cast<T&&>(x);
  }
  consteval void pop_back() { --n_; }
  consteval T& back() { return p_[n_ - 1]; }
  consteval T& operator[](std::size_t i) { return p_[i]; }
  consteval const T& operator[](std::size_t i) const { return p_[i]; }
  consteval std::size_t size() const { return n_; }
  consteval bool empty() const { return n_ == 0; }
  consteval T* begin() { return p_; }
  consteval T* end() { return p_ + n_; }
  consteval const T* begin() const { return p_; }
  consteval const T* end() const { return p_ + n_; }

private:
  T* p_ = nullptr;
  std::size_t n_ = 0;
  std::size_t c_ = 0;
};

// Do two spellings agree?
consteval bool same(const char* a, const char* b) {
  while (*a != '\0' && *a == *b) {
    ++a;
    ++b;
  }
  return *a == *b;
}

// Rule names: a hash table of rule indices keyed by spelling.
class name_table {
public:
  consteval name_table() = default;
  // The rule named `name`, or none.
  consteval std::size_t find(const char* name) const {
    if (slots_.empty())
      return none;
    for (std::size_t i = hash(name) & (slots_.size() - 1);; i = (i + 1) & (slots_.size() - 1)) {
      if (slots_[i].spelling == nullptr)
        return none;
      if (same(slots_[i].spelling, name))
        return slots_[i].rule;
    }
  }
  consteval void insert(const char* name, std::size_t rule) {
    if (2 * (count_ + 1) > slots_.size())
      grow();
    place(name, rule);
    ++count_;
  }

private:
  struct slot {
    const char* spelling = nullptr;
    std::size_t rule = none;
  };
  static consteval std::size_t hash(const char* s) {
    std::size_t h = 5381;
    for (; *s != '\0'; ++s)
      h = h * 33 + static_cast<unsigned char>(*s);
    return h;
  }
  consteval void place(const char* name, std::size_t rule) {
    std::size_t i = hash(name) & (slots_.size() - 1);
    while (slots_[i].spelling != nullptr)
      i = (i + 1) & (slots_.size() - 1);
    slots_[i].spelling = name;
    slots_[i].rule = rule;
  }
  consteval void grow() {
    buf<slot> old = static_cast<buf<slot>&&>(slots_);
    slots_ = buf<slot>(old.empty() ? 16 : old.size() * 2);
    for (const slot& s : old)
      if (s.spelling != nullptr)
        place(s.spelling, s.rule);
  }
  buf<slot> slots_;
  std::size_t count_ = 0;
};

enum class kind : unsigned char { literal, set, ref, sequence, choice, star, plus, optional };

// One item of a character class: a single character, or a range.
struct set_item {
  token first;
  token last;
  bool is_range = false;
};

// A node of a rule's expression. `at` is the index of its token in the input.
struct node {
  consteval node() = default;
  consteval explicit node(kind kind_) : k(kind_) {}
  kind k = kind::literal;
  std::size_t at = none;
  std::size_t rule = none;        // ref: the rule it names
  bool unresolved = false;        // ref: names no rule (or the cursor, with no name yet)
  bool by_pointer = false;        // ref: held through a std::unique_ptr
  bool nullable = false;
  buf<std::size_t> kids;
  buf<set_item> items;
};

struct rule_def {
  token name;
  std::string_view spelling;
  std::size_t at = none;          // the index of the name token
  std::size_t root = none;
  bool nullable = false;
  buf<node> nodes;
};

// The tokens [first, second) of a rule's expression.
struct body_range {
  std::size_t first = 0;
  std::size_t second = 0;
};

// A use of a rule, reached without consuming input: an edge of the left-call graph.
struct left_edge {
  std::size_t to;
  std::size_t at;
};

class model {
public:
  consteval explicit model(token_sequence ts) : ts_(ts), t_(ts.begin(), ts.size()), n_(ts.size()), cursor_(ts.size()) {
    sp_ = new const char*[n_];
    ch_ = new char[n_];
    kd_ = new std::meta::token_kind[n_];
    for (std::size_t i = 0; i < n_; ++i) {
      sp_[i] = std::meta::stringize(t_[i]);
      ch_[i] = sp_[i][0] != '\0' && sp_[i][1] == '\0' ? sp_[i][0] : '\0';
      kd_[i] = std::meta::token_kind_of(t_[i]);
      if (mx::__is_completion(t_[i]))
        cursor_ = i;
    }
  }

  model(const model&) = delete;
  constexpr ~model() {
    delete[] sp_;
    delete[] ch_;
    delete[] kd_;
  }

  consteval bool completing() const { return cursor_ < n_; }
  consteval bool failed() const { return failed_; }
  // The input has a name being typed at the cursor, so there is nothing to expand.
  consteval bool incomplete() const { return incomplete_; }
  // The input starts with a name and a '{' (so there is a namespace to declare).
  consteval bool named() const { return named_; }

  // Reads the rules from the input; reports what is malformed.
  consteval void read() {
    if (n_ < 2 || !is_identifier(0) || ch_[1] != '{') {
      error(0, "grammar! expects a name and a braced list of rules");
      return;
    }
    named_ = true;
    std::size_t close = 1;
    for (int depth = 0; close < n_; ++close) {
      if (opens(close))
        ++depth;
      else if (closes(close))
        --depth;
      if (depth == 0)
        break;
    }
    if (close + 1 < n_)
      error(close + 1, "unexpected tokens after '}'");
    // The rules: slices of the tokens between the braces, ended by ';'.
    std::size_t begin = 2;
    int depth = 0;
    for (std::size_t i = 2; i < close; ++i) {
      if (opens(i))
        ++depth;
      else if (closes(i))
        --depth;
      else if (depth == 0 && ch_[i] == ';') {
        slice(begin, i, i);
        begin = i + 1;
      }
    }
    if (begin < close) // a last rule with no ';'
      slice(begin, close, close - 1);
    if (rules_.empty() && !failed_)
      error(0, "grammar! needs at least one rule");
    if (failed_)
      return;
    for (std::size_t r = 0; r < rules_.size(); ++r)
      body(r);
    bodies_read_ = true;
    if (failed_)
      return;
    resolve();
    // While completing, an unfinished input (a name that is no rule yet) is
    // what is being typed: go on, to offer the names.
    if (failed_ && !completing())
      return;
    analyze();
    offer();
  }

  // The text after read() found the grammar valid.
  consteval token_sequence expansion() {
    token_sequence forwards;
    for (const rule_def& r : rules_) {
      const token fn = std::meta::id("parse_", r.spelling);
      const token def = r.name;
      forwards += ^^{ struct \(def); template <class = int> auto \(fn)(std::string_view); };
    }
    token_sequence structs;
    for (std::size_t r : order_)
      structs += rule_struct(r);
    const token ns = t_[0];
    return ^^{
      namespace \(ns) {
        \(forwards)
        \(structs)
      }
    };
  }

  // The recovery of a failed invocation, after read() reported an error: the
  // expansion of the rules defined in the input (a duplicate's first
  // definition). read() stops at the first stage that reports an error; the
  // stages the code needs run here and report no diagnostic. The rule bodies
  // still set their roles: each is read once, in read() or here. A use of an
  // undefined rule is a std::monostate that matches nothing; a rule whose
  // expression does not parse has a std::monostate value and matches nothing.
  consteval token_sequence recovery() {
    quiet_ = true;
    if (!bodies_read_)
      for (std::size_t r = 0; r < rules_.size(); ++r)
        body(r);
    for (rule_def& r : rules_)
      if (r.root == none)
        r.nodes = buf<node>();
    resolve();
    reachability();
    order_ = buf<std::size_t>();
    order();
    return expansion();
  }

private:
  // ---------------------------------------------------------- the tokens ----

  consteval bool opens(std::size_t i) const {
    return ch_[i] == '{' || ch_[i] == '(' || ch_[i] == '[';
  }
  consteval bool closes(std::size_t i) const {
    return ch_[i] == '}' || ch_[i] == ')' || ch_[i] == ']';
  }
  consteval bool is_identifier(std::size_t i) const { return kd_[i] == std::meta::token_kind::identifier; }
  consteval bool is_name(std::size_t i) const {
    return kd_[i] == std::meta::token_kind::identifier || kd_[i] == std::meta::token_kind::keyword;
  }
  consteval bool is_string(std::size_t i) const {
    return kd_[i] == std::meta::token_kind::literal && sp_[i][0] == '"';
  }
  consteval bool is_char(std::size_t i) const {
    if (kd_[i] != std::meta::token_kind::literal || sp_[i][0] != '\'' || sp_[i][1] == '\0')
      return false;
    const char* last = sp_[i] + 1;
    while (last[1] != '\0')
      ++last;
    return *last == '\'' && last != sp_[i];
  }

  // ---------------------------------------------------------- diagnostics ----

  // Nothing is reported while completing: the input is not finished. (Nor
  // while the recovery runs the stages read() did not reach.)
  consteval void error(std::size_t at, std::string_view message, mx::__diagnostic_fixit fix = {}) {
    failed_ = true;
    if (!completing() && !quiet_)
      (void)mx::__error(t_[at], message, fix);
  }
  consteval void note(std::size_t at, std::string_view message) const {
    if (!completing() && !quiet_)
      (void)mx::__note(t_[at], message);
  }

  // ------------------------------------------------------------- the rules ----

  // The tokens [begin, end) are one rule; `where` is the token to point at when
  // the slice is empty.
  consteval void slice(std::size_t begin, std::size_t end, std::size_t where) {
    if (begin == end) {
      error(where, "expected a rule name");
      return;
    }
    if (!is_identifier(begin)) {
      error(begin, "expected a rule name");
      return;
    }
    if (end - begin < 2 || ch_[begin + 1] != '=') {
      error(begin, "expected '=' after rule name", mx::__insert_after(t_[begin], " ="));
      return;
    }
    if (const std::size_t seen = names_.find(sp_[begin]); seen != none) {
      error(begin, "duplicate rule '" + std::string(sp_[begin]) + "'");
      note(rules_[seen].at, "first defined here");
      return;
    }
    names_.insert(sp_[begin], rules_.size());
    (void)mx::__role(t_[begin], mx::__semantic_token_kind::class_,
                     static_cast<unsigned>(mx::__semantic_token_modifier::declaration));
    rule_def r;
    r.name = t_[begin];
    r.spelling = std::string_view(sp_[begin]);
    r.at = begin;
    rules_.push_back(std::move(r));
    bodies_.push_back({begin + 2, end});
    if (begin + 2 == end)
      error(begin + 1, "expected a rule body");
  }

  // ---------------------------------------------------------- the grammar ----
  //   choice  = sequence ('/' sequence)*
  //   sequence = postfix+
  //   postfix = primary ('*' | '+' | '?')*
  //   primary = "string" | '[' class ']' | '(' choice ')' | name

  consteval void body(std::size_t r) {
    cur_ = r;
    pos_ = bodies_[r].first;
    end_ = bodies_[r].second;
    if (pos_ == end_)
      return;
    std::size_t root = choice();
    if (root == none)
      return;
    if (pos_ < end_) {
      error(pos_, "unexpected '" + std::string(sp_[pos_]) + "' in a rule");
      return;
    }
    rules_[r].root = root;
  }

  consteval std::size_t add(node n) {
    rules_[cur_].nodes.push_back(std::move(n));
    return rules_[cur_].nodes.size() - 1;
  }

  consteval bool at(char c) const { return pos_ < end_ && ch_[pos_] == c; }

  consteval bool starts_primary() const {
    return pos_ < end_ && (pos_ == cursor_ || ch_[pos_] == '(' || ch_[pos_] == '[' || kd_[pos_] == std::meta::token_kind::literal ||
                           is_name(pos_));
  }

  consteval std::size_t choice() {
    std::size_t first = sequence();
    if (first == none || !at('/'))
      return first;
    node n{kind::choice};
    n.at = pos_;
    n.kids.push_back(first);
    while (at('/')) {
      ++pos_;
      std::size_t next = sequence();
      if (next == none)
        return none;
      n.kids.push_back(next);
    }
    return add(std::move(n));
  }

  consteval std::size_t sequence() {
    buf<std::size_t> parts;
    const std::size_t begin = pos_;
    while (starts_primary()) {
      std::size_t part = postfix();
      if (part == none)
        return none;
      parts.push_back(part);
    }
    if (parts.empty()) {
      // At the end of the rule the cursor may be the ';' after it: a rule is
      // being typed there.
      if (completing() && pos_ == end_ && cursor_ == end_) {
        node n{kind::ref};
        n.at = end_;
        n.unresolved = true;
        incomplete_ = true;
        return add(std::move(n));
      }
      error(pos_ < end_ ? pos_ : end_ - 1, "expected a rule name, a string, a character class or '('");
      return none;
    }
    if (parts.size() == 1)
      return parts[0];
    node n{kind::sequence};
    n.at = begin;
    n.kids = std::move(parts);
    return add(std::move(n));
  }

  consteval std::size_t postfix() {
    std::size_t inner = primary();
    while (inner != none && pos_ < end_ && (ch_[pos_] == '*' || ch_[pos_] == '+' || ch_[pos_] == '?')) {
      node n{ch_[pos_] == '*' ? kind::star : ch_[pos_] == '+' ? kind::plus : kind::optional};
      n.at = pos_;
      n.kids.push_back(inner);
      inner = add(std::move(n));
      ++pos_;
    }
    return inner;
  }

  consteval std::size_t primary() {
    const std::size_t i = pos_;
    if (i == cursor_) {
      // The name being typed (its spelling is not the text typed so far).
      ++pos_;
      node n{kind::ref};
      n.at = i;
      n.unresolved = true;
      incomplete_ = true;
      return add(std::move(n));
    }
    if (ch_[i] == '(') {
      ++pos_;
      std::size_t inner = choice();
      if (inner == none)
        return none;
      if (!at(')')) {
        error(i, "expected ')'");
        return none;
      }
      ++pos_;
      return inner;
    }
    if (ch_[i] == '[')
      return char_class();
    if (kd_[i] == std::meta::token_kind::literal) {
      if (!is_string(i)) {
        error(i, "expected a string literal");
        return none;
      }
      ++pos_;
      (void)mx::__role(t_[i], mx::__semantic_token_kind::string);
      node n{kind::literal};
      n.at = i;
      return add(std::move(n));
    }
    if (is_name(i)) {
      ++pos_;
      node n{kind::ref};
      n.at = i;
      return add(std::move(n));
    }
    error(i, "expected a rule name, a string, a character class or '('");
    return none;
  }

  // '[' (char ['-' char])+ ']'
  consteval std::size_t char_class() {
    const std::size_t open = pos_++;
    node n{kind::set};
    n.at = open;
    while (pos_ < end_ && ch_[pos_] != ']') {
      if (!is_char(pos_)) {
        error(pos_, "expected a character literal");
        return none;
      }
      set_item item{t_[pos_], t_[pos_], false};
      ++pos_;
      if (at('-')) {
        if (pos_ + 1 >= end_ || !is_char(pos_ + 1)) {
          error(pos_, "expected a character literal after '-'");
          return none;
        }
        item.last = t_[pos_ + 1];
        item.is_range = true;
        pos_ += 2;
      }
      n.items.push_back(item);
    }
    if (!at(']')) {
      error(open, "expected ']'");
      return none;
    }
    (void)mx::__role(t_[open], t_[pos_], mx::__semantic_token_kind::regexp);
    ++pos_;
    if (n.items.empty()) {
      error(open, "a character class needs at least one character");
      return none;
    }
    return add(std::move(n));
  }

  // ------------------------------------------------------------ analysis ----

  // Every reference names a rule.
  consteval void resolve() {
    for (std::size_t r = 0; r < rules_.size(); ++r) {
      for (node& n : rules_[r].nodes) {
        if (n.k != kind::ref || n.unresolved)
          continue;
        if (const std::size_t found = names_.find(sp_[n.at]); found != none) {
          n.rule = found;
          continue;
        }
        n.unresolved = true;
        undefined(n.at);
      }
    }
  }

  consteval void undefined(std::size_t at) {
    failed_ = true;
    if (completing() || quiet_)
      return;
    std::vector<std::string_view> candidates;
    candidates.reserve(rules_.size());
    for (const rule_def& r : rules_)
      candidates.push_back(r.spelling);
    const std::string_view near = macro_kit::closest(std::string_view(sp_[at]), candidates);
    if (near.empty())
      (void)mx::__error(t_[at], "undefined rule '" + std::string(sp_[at]) + "'");
    else
      (void)mx::__error(t_[at], "undefined rule '" + std::string(sp_[at]) + "'; did you mean '" + std::string(near) + "'?",
                        mx::__replace(t_[at], t_[at], near));
  }

  // Which rules match the empty string.
  consteval bool nullable_of(rule_def& r, std::size_t k) {
    node& n = r.nodes[k];
    bool v = false;
    switch (n.k) {
    case kind::literal:
      v = sp_[n.at][0] == '"' && sp_[n.at][1] == '"' && sp_[n.at][2] == '\0'; // ""
      break;
    case kind::set:
      v = false;
      break;
    case kind::ref:
      v = n.rule != none && rules_[n.rule].nullable;
      break;
    case kind::sequence:
      v = true;
      for (std::size_t kid : n.kids)
        v = nullable_of(r, kid) && v;
      break;
    case kind::choice:
      v = false;
      for (std::size_t kid : n.kids)
        v = nullable_of(r, kid) || v;
      break;
    case kind::star:
    case kind::optional:
      (void)nullable_of(r, n.kids[0]);
      v = true;
      break;
    case kind::plus:
      v = nullable_of(r, n.kids[0]);
      break;
    }
    r.nodes[k].nullable = v;
    return v;
  }

  // The uses of rules at the start of rule r's expression, up to the first
  // part that cannot match the empty string: `at_left` is whether the node is
  // still at that start.
  consteval void left_of(std::size_t r, std::size_t k, bool at_left) {
    const node& n = rules_[r].nodes[k];
    switch (n.k) {
    case kind::literal:
    case kind::set:
      break;
    case kind::ref:
      if (n.at == cursor_) {
        cursor_rule_ = r;
        cursor_left_ = at_left;
      }
      if (at_left && n.rule != none)
        left_[r].push_back({n.rule, n.at});
      break;
    case kind::sequence:
      for (std::size_t kid : n.kids) {
        left_of(r, kid, at_left);
        at_left = at_left && rules_[r].nodes[kid].nullable;
      }
      break;
    case kind::choice:
      for (std::size_t kid : n.kids)
        left_of(r, kid, at_left);
      break;
    case kind::star:
    case kind::plus:
    case kind::optional:
      left_of(r, n.kids[0], at_left);
      break;
    }
  }

  consteval void analyze() {
    const std::size_t count = rules_.size();
    for (bool changed = true; changed;) {
      changed = false;
      for (rule_def& r : rules_)
        if (nullable_of(r, r.root) && !r.nullable) {
          r.nullable = true;
          changed = true;
        }
    }
    left_ = buf<buf<left_edge>>(count);
    for (std::size_t r = 0; r < count; ++r)
      left_of(r, rules_[r].root, true);
    if (completing() && failed_)
      return;
    left_recursion();
    if (failed_)
      return;
    unused();
    reachability();
    order();
  }

  // Each use that closes a cycle of left calls is reported once, with a note
  // for each other rule along the cycle.
  consteval void left_recursion() {
    struct frame {
      std::size_t rule;
      std::size_t edge;
    };
    const std::size_t count = rules_.size();
    buf<unsigned char> color(count); // 1: on the stack, 2: done
    buf<frame> stack;
    for (std::size_t start = 0; start < count; ++start) {
      if (color[start] != 0)
        continue;
      color[start] = 1;
      stack.push_back({start, 0});
      while (!stack.empty()) {
        const frame top = stack.back();
        if (top.edge == left_[top.rule].size()) {
          color[top.rule] = 2;
          stack.pop_back();
          continue;
        }
        ++stack.back().edge;
        const left_edge e = left_[top.rule][top.edge];
        if (color[e.to] == 0) {
          color[e.to] = 1;
          stack.push_back({e.to, 0});
        } else if (color[e.to] == 1) {
          error(e.at, "left recursion: '" + std::string(rules_[e.to].spelling) +
                          "' can reach itself without consuming input");
          bool inside = false;
          for (const frame& f : stack) {
            if (inside)
              note(rules_[f.rule].at, "through '" + std::string(rules_[f.rule].spelling) + "'");
            if (f.rule == e.to)
              inside = true;
          }
        }
      }
    }
  }

  // The rules that cannot be reached from the start rule.
  consteval void unused() {
    buf<unsigned char> seen(rules_.size());
    buf<std::size_t> work;
    work.push_back(0);
    seen[0] = 1;
    while (!work.empty()) {
      const std::size_t r = work.back();
      work.pop_back();
      for (const node& n : rules_[r].nodes)
        if (n.k == kind::ref && n.rule != none && !seen[n.rule]) {
          seen[n.rule] = 1;
          work.push_back(n.rule);
        }
    }
    for (std::size_t r = 1; r < rules_.size(); ++r)
      if (!seen[r] && !completing())
        (void)mx::__warning(rules_[r].name, "rule '" + std::string(rules_[r].spelling) + "' is never used");
  }

  // The rule names the editor can complete at the cursor: any, except where
  // the use would be left recursive (the rule itself, and the rules that
  // reach it without consuming input).
  consteval void offer() const {
    if (!completing() || cursor_rule_ == none)
      return;
    buf<unsigned char> excluded(rules_.size());
    if (cursor_left_) {
      excluded[cursor_rule_] = 1;
      for (bool changed = true; changed;) {
        changed = false;
        for (std::size_t r = 0; r < rules_.size(); ++r)
          for (const left_edge& e : left_[r])
            if (excluded[e.to] && !excluded[r]) {
              excluded[r] = 1;
              changed = true;
            }
      }
    }
    for (std::size_t r = 0; r < rules_.size(); ++r)
      if (!excluded[r])
        (void)mx::__complete(t_[cursor_], rules_[r].spelling, rules_[r].spelling, mx::__completion_kind::class_,
                             "rule");
  }

  // A reference from S to Q is held by pointer when Q can reach S. Since S
  // reaches Q by that reference, that is when both are in one strongly
  // connected component of the references between rules (Tarjan, with an
  // explicit stack).
  consteval void reachability() {
    struct frame {
      std::size_t rule;
      std::size_t edge;
    };
    const std::size_t count = rules_.size();
    buf<buf<std::size_t>> edges(count);
    for (std::size_t r = 0; r < count; ++r)
      for (const node& n : rules_[r].nodes)
        if (n.k == kind::ref && n.rule != none)
          edges[r].push_back(n.rule);
    buf<std::size_t> index(count, none), low(count), component(count, none);
    buf<unsigned char> open(count);
    buf<std::size_t> pending;
    buf<frame> stack;
    std::size_t counter = 0;
    std::size_t components = 0;
    for (std::size_t start = 0; start < count; ++start) {
      if (index[start] != none)
        continue;
      index[start] = low[start] = counter++;
      pending.push_back(start);
      open[start] = 1;
      stack.push_back({start, 0});
      while (!stack.empty()) {
        const frame top = stack.back();
        if (top.edge < edges[top.rule].size()) {
          ++stack.back().edge;
          const std::size_t to = edges[top.rule][top.edge];
          if (index[to] == none) {
            index[to] = low[to] = counter++;
            pending.push_back(to);
            open[to] = 1;
            stack.push_back({to, 0});
          } else if (open[to] && index[to] < low[top.rule]) {
            low[top.rule] = index[to];
          }
          continue;
        }
        if (low[top.rule] == index[top.rule]) {
          for (std::size_t member = none; member != top.rule;) {
            member = pending.back();
            pending.pop_back();
            open[member] = 0;
            component[member] = components;
          }
          ++components;
        }
        stack.pop_back();
        if (!stack.empty() && low[top.rule] < low[stack.back().rule])
          low[stack.back().rule] = low[top.rule];
      }
    }
    for (std::size_t s = 0; s < count; ++s)
      for (node& n : rules_[s].nodes)
        if (n.k == kind::ref && n.rule != none)
          n.by_pointer = component[n.rule] == component[s];
  }

  // The rules, each after the rules it holds by value (a depth-first
  // post-order over the by-value references).
  consteval void order() {
    struct frame {
      std::size_t rule;
      std::size_t node;
    };
    const std::size_t count = rules_.size();
    buf<unsigned char> state(count);
    buf<frame> stack;
    for (std::size_t start = 0; start < count; ++start) {
      if (state[start] != 0)
        continue;
      state[start] = 1;
      stack.push_back({start, 0});
      while (!stack.empty()) {
        const frame top = stack.back();
        const rule_def& r = rules_[top.rule];
        if (top.node == r.nodes.size()) {
          order_.push_back(top.rule);
          stack.pop_back();
          continue;
        }
        ++stack.back().node;
        const node& n = r.nodes[top.node];
        if (n.k == kind::ref && n.rule != none && !n.by_pointer && state[n.rule] == 0) {
          state[n.rule] = 1;
          stack.push_back({n.rule, 0});
        }
      }
    }
  }

  // ------------------------------------------------------------ the code ----

  consteval token_sequence integer(std::size_t i) const { return std::meta::tokenize(std::to_string(i)); }

  // The C++ type of node k of rule r.
  consteval token_sequence type_of(const rule_def& r, std::size_t k) const {
    const node& n = r.nodes[k];
    switch (n.k) {
    case kind::literal:
    case kind::set:
      return ^^{ std::string_view };
    case kind::ref: {
      if (n.unresolved) // (only in a recovery)
        return ^^{ std::monostate };
      const token use = t_[n.at];
      if (n.by_pointer)
        return ^^{ std::unique_ptr<\(use)> };
      return ^^{ \(use) };
    }
    case kind::sequence: {
      const token_sequence parts = type_list(r, n);
      return ^^{ std::tuple<\(parts)> };
    }
    case kind::choice: {
      const token_sequence parts = type_list(r, n);
      return ^^{ std::variant<\(parts)> };
    }
    case kind::star:
    case kind::plus: {
      const token_sequence inner = type_of(r, n.kids[0]);
      return ^^{ std::vector<\(inner)> };
    }
    case kind::optional: {
      const token_sequence inner = type_of(r, n.kids[0]);
      return ^^{ std::optional<\(inner)> };
    }
    }
    return ^^{};
  }

  consteval token_sequence type_list(const rule_def& r, const node& n) const {
    token_sequence parts;
    for (std::size_t i = 0; i < n.kids.size(); ++i) {
      if (i != 0)
        parts += ^^{ , };
      parts += type_of(r, n.kids[i]);
    }
    return parts;
  }

  consteval token node_name(std::size_t k) const { return std::meta::id("parse_node_", macro_kit::digits(k)); }

  // The member function that parses node k of rule r into `out` and advances
  // `pos`, leaving it where it was on failure.
  consteval token_sequence node_function(const rule_def& r, std::size_t k) const {
    const node& n = r.nodes[k];
    const token fn = node_name(k);
    switch (n.k) {
    case kind::literal: {
      const token text = t_[n.at];
      return ^^{
        template <class Out> static bool \(fn)(std::string_view in, std::size_t& pos, Out& out) {
          constexpr std::string_view literal = \(text);
          if (!in.substr(pos).starts_with(literal))
            return false;
          out = in.substr(pos, literal.size());
          pos += literal.size();
          return true;
        }
      };
    }
    case kind::set: {
      token_sequence test;
      for (std::size_t i = 0; i < n.items.size(); ++i) {
        const set_item& item = n.items[i];
        if (i != 0)
          test += ^^{ || };
        const token first = item.first;
        const token last = item.last;
        if (item.is_range)
          test += ^^{ (c >= \(first) && c <= \(last)) };
        else
          test += ^^{ c == \(first) };
      }
      return ^^{
        template <class Out> static bool \(fn)(std::string_view in, std::size_t& pos, Out& out) {
          if (pos == in.size())
            return false;
          const char c = in[pos];
          if (!(\(test)))
            return false;
          out = in.substr(pos, 1);
          ++pos;
          return true;
        }
      };
    }
    case kind::ref: {
      if (n.unresolved) // (only in a recovery)
        return ^^{
          template <class Out> static bool \(fn)(std::string_view, std::size_t&, Out&) { return false; }
        };
      if (n.by_pointer)
        return ^^{
          template <class Out> static bool \(fn)(std::string_view in, std::size_t& pos, Out& out) {
            out = std::make_unique<typename Out::element_type>();
            if (out->parse_at(in, pos))
              return true;
            out.reset();
            return false;
          }
        };
      return ^^{
        template <class Out> static bool \(fn)(std::string_view in, std::size_t& pos, Out& out) {
          return out.parse_at(in, pos);
        }
      };
    }
    case kind::sequence: {
      token_sequence chain;
      for (std::size_t i = 0; i < n.kids.size(); ++i) {
        if (i != 0)
          chain += ^^{ && };
        const token kid = node_name(n.kids[i]);
        const token_sequence index = integer(i);
        chain += ^^{ \(kid)(in, pos, std::get<\(index)>(out)) };
      }
      return ^^{
        template <class Out> static bool \(fn)(std::string_view in, std::size_t& pos, Out& out) {
          const std::size_t start = pos;
          if (\(chain))
            return true;
          pos = start;
          return false;
        }
      };
    }
    case kind::choice: {
      token_sequence tries;
      for (std::size_t i = 0; i < n.kids.size(); ++i) {
        const token kid = node_name(n.kids[i]);
        const token_sequence index = integer(i);
        tries += ^^{
          if (\(kid)(in, pos, out.template emplace<\(index)>()))
            return true;
        };
      }
      return ^^{
        template <class Out> static bool \(fn)(std::string_view in, std::size_t& pos, Out& out) {
          \(tries)
          return false;
        }
      };
    }
    case kind::star:
    case kind::plus: {
      const token kid = node_name(n.kids[0]);
      if (n.k == kind::plus)
        return ^^{
          template <class Out> static bool \(fn)(std::string_view in, std::size_t& pos, Out& out) {
            for (;;) {
              const std::size_t before = pos;
              typename Out::value_type element{};
              if (!\(kid)(in, pos, element))
                break;
              out.push_back(std::move(element));
              if (pos == before)
                break;
            }
            return !out.empty();
          }
        };
      return ^^{
        template <class Out> static bool \(fn)(std::string_view in, std::size_t& pos, Out& out) {
          for (;;) {
            const std::size_t before = pos;
            typename Out::value_type element{};
            if (!\(kid)(in, pos, element))
              break;
            out.push_back(std::move(element));
            if (pos == before)
              break;
          }
          return true;
        }
      };
    }
    case kind::optional: {
      const token kid = node_name(n.kids[0]);
      return ^^{
        template <class Out> static bool \(fn)(std::string_view in, std::size_t& pos, Out& out) {
          out.emplace();
          if (!\(kid)(in, pos, *out))
            out.reset();
          return true;
        }
      };
    }
    }
    return ^^{};
  }

  consteval token_sequence rule_struct(std::size_t index) const {
    const rule_def& r = rules_[index];
    const token def = r.name;
    const token fn = std::meta::id("parse_", r.spelling);
    if (r.root == none) // (only in a recovery: the expression did not parse)
      return ^^{
        struct \(def) {
          using parse_self = [: std::meta::current_class() :];
          std::monostate value;
          std::string_view text;
          bool parse_at(std::string_view, std::size_t&) { return false; }
          template <class Dependent> friend auto \(fn)(std::string_view) {
            using self = std::conditional_t<std::is_void_v<Dependent>, void, parse_self>;
            return std::optional<self>{};
          }
        };
      };
    const token root = node_name(r.root);
    const token_sequence value_type = type_of(r, r.root);
    token_sequence functions;
    for (std::size_t k = 0; k < r.nodes.size(); ++k)
      functions += node_function(r, k);
    return ^^{
      struct \(def) {
        using parse_self = [: std::meta::current_class() :];
        \(value_type) value;
        std::string_view text;
        \(functions)
        bool parse_at(std::string_view in, std::size_t& pos) {
          const std::size_t start = pos;
          if (!\(root)(in, pos, value)) {
            pos = start;
            return false;
          }
          text = in.substr(start, pos - start);
          return true;
        }
        // (A template, so that the struct is built where it is used: here a
        // rule it holds through a pointer may not be complete yet.)
        template <class Dependent> friend auto \(fn)(std::string_view in) {
          using self = std::conditional_t<std::is_void_v<Dependent>, void, parse_self>;
          std::optional<self> result{std::in_place};
          std::size_t pos = 0;
          if (!result->parse_at(in, pos) || pos != in.size())
            return std::optional<self>{};
          return result;
        }
      };
    };
  }

  token_sequence ts_;
  std::span<const token> t_;
  std::size_t n_;
  std::size_t cursor_;
  const char** sp_;     // the spelling of each token
  char* ch_;            // the character of a one-character token, else 0 (compared often)
  std::meta::token_kind* kd_;
  bool failed_ = false;
  bool incomplete_ = false;
  bool named_ = false;
  bool bodies_read_ = false; // read() parsed every rule's expression
  bool quiet_ = false;       // the recovery runs the stages read() did not reach

  buf<rule_def> rules_;
  buf<body_range> bodies_; // the tokens of each rule's expression
  name_table names_;
  std::size_t cur_ = 0;
  std::size_t pos_ = 0;
  std::size_t end_ = 0;

  buf<buf<left_edge>> left_;
  buf<std::size_t> order_;
  std::size_t cursor_rule_ = none;
  bool cursor_left_ = false;
};

} // namespace grammar_lib

// (A default argument: without one, grammar!() is refused before the macro
// runs, as "no matching function".)
__macro grammar(std::meta::token_sequence ts = ^^{}) {
  if (ts.empty()) {
    std::constexpr_error_str("grammar", "grammar! expects a name and a braced list of rules");
    return ^^{};
  }
  namespace mx = std::meta::__x;
  grammar_lib::model g(ts);
  g.read();
  if (g.failed() && !g.completing()) {
    // What the macro defines is recovered from the rules defined in the
    // input, so the code after the invocation sees it.
    if (g.named())
      (void)mx::__recover(g.recovery());
    return ^^{};
  }
  if (g.failed() || g.incomplete())
    return ^^{};
  return g.expansion();
}

#endif // GRAMMAR_H
