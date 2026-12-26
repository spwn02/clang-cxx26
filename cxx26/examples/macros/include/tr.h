// tr!: a message key looked up in a catalog while the program compiles.
//
//   inline constexpr i18n::catalog messages = {
//       {"greeting.hello", "Hello, {name}!"},
//       {"cart.items", "{count} items in your cart"},
//       {"cart.empty", "Your cart is empty"},
//   };
//
//   tr!<messages>(greeting.hello, name = std::string("Ann"))   // "Hello, Ann!"
//   tr!<messages>(cart.items, count = 3)                       // "3 items in your cart"
//   tr!<messages>(cart.empty)                                  // "Your cart is empty"
//
// The key is names joined by '.', written as tokens (a segment is an
// identifier or a keyword). The arguments follow, each `name = expression`,
// separated by commas outside (), [] and {}. A message's text names its
// arguments in braces, `{name}`; `{{` and `}}` are braces; any other brace is
// an error.
//
// The expansion is one call, `::std::format("<text with {N}>", (arg0), ...)`:
// the arguments are numbered in the order they are written, a placeholder
// used twice reuses its number, so each argument is evaluated once, whatever
// the text does with it. A user expression is spliced in parentheses.
//
// Errors are located at the key (its first segment to its last) or, for an
// argument, at the argument; an argument no placeholder uses is a warning with
// a fix-it that removes it. The result is a run-time std::string (constant
// evaluation is not promised: libc++'s constexpr std::format has bugs).
//
// In an editor, hover on a known key shows its message text, as the catalog
// writes it.

#ifndef TR_H
#define TR_H

#include <meta>
#include <__meta/token_locations.h>

#include <cstddef>
#include <debugging>
#include <format>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "macro_kit.h"

namespace i18n {

// One message of a catalog: its key, and its text with {name} placeholders.
struct entry {
  std::string_view key, text;
};

using catalog = std::initializer_list<entry>;

namespace detail {

namespace mx = std::meta::__x;
using std::meta::token;
using std::meta::token_sequence;

consteval bool is_name_start(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
consteval bool is_name_char(char c) { return is_name_start(c) || (c >= '0' && c <= '9'); }

consteval bool is_identifier(std::string_view s) {
  if (s.empty() || !is_name_start(s[0]))
    return false;
  for (char c : s)
    if (!is_name_char(c))
      return false;
  return true;
}

// One argument, `name = expression`: tokens [name, last] of the invocation,
// the expression from `expression`; `comma` is the token before it.
struct argument {
  std::size_t name;
  std::size_t expression;
  std::size_t last;
  std::size_t comma;
  std::string_view text;
  bool used = false;
};

// A candidate for completing a key segment.
struct candidate {
  std::string_view segment;
  std::string_view text; // the message text, when the segment ends a key
  bool ends_key = false;
};

// The parse of one invocation, which also writes the code it expands to.
// Errors are reported where they are and the parse goes on when it can, so
// that every error is reported at once; `failed()` says whether any was.
// While the editor is completing nothing is reported, and the arguments are
// still injected so that C++ completion works inside them.
class translation {
public:
  consteval translation(std::span<const entry> messages, token_sequence ts)
      : messages_(messages), ts_(ts), t_(ts.begin(), ts.size()), n_(ts.size()),
        completing_(macro_kit::completing(ts)) {}

  consteval void parse() {
    split();
    if (completing_ && cursor_ < key_end_)
      offer_segments();
    const bool key_ok = read_key();
    read_arguments();
    if (!key_ok)
      return;
    const entry* found = find();
    if (found == nullptr) {
      unknown_key();
      return;
    }
    rewrite(*found);
    if (!failed_)
      report_unused();
  }

  consteval bool failed() const { return failed_; }
  consteval bool completing() const { return completing_; }

  // The format string literal and the call's arguments, ", (a), (b), ...".
  consteval token_sequence format_literal() const { return std::meta::tokenize(macro_kit::quote(rewritten_)); }

  // (While completing an input that is not finished, these are injected
  // alone, with an empty format string.)
  consteval token_sequence call_arguments() const {
    token_sequence out;
    for (const argument& a : arguments_) {
      const token_sequence expression = ts_.subseq(a.expression, a.last + 1 - a.expression);
      out += ^^{ , (\(expression)) };
    }
    return out;
  }

private:
  std::span<const entry> messages_;
  token_sequence ts_;
  std::span<const token> t_;
  std::size_t n_;
  bool completing_;
  bool failed_ = false;
  std::size_t cursor_ = 0;            // the completion token (n_ when none)
  std::size_t key_end_ = 0;           // the first token after the key (a comma, or n_)
  std::size_t key_last_ = 0;          // the last token of the key
  std::vector<std::size_t> commas_;   // the top-level commas
  std::string key_;                   // the dotted key
  std::vector<argument> arguments_;   // in the order written
  std::vector<std::string_view> invalid_; // names of arguments with no expression: not "missing" too
  std::string rewritten_;             // the text, with {N} for {name}

  // ---------------------------------------------------------- diagnostics ----

  consteval std::string text_of(std::size_t i) const { return std::string(std::meta::stringize(t_[i])); }

  consteval void error(token at, const std::string& message, mx::__diagnostic_fixit fix = {}) {
    failed_ = true;
    if (!completing_)
      (void)mx::__error(at, message, fix);
  }

  // At the key, from its first segment to its last.
  consteval void key_error(const std::string& message, mx::__diagnostic_fixit fix = {}) {
    failed_ = true;
    if (!completing_)
      (void)mx::__error(t_[0], t_[key_last_], message, fix);
  }

  // ---------------------------------------------------------------- input ----

  // Finds the top-level commas, the end of the key and the completion token.
  consteval void split() {
    cursor_ = n_;
    std::size_t depth = 0;
    for (std::size_t i = 0; i < n_; ++i) {
      if (mx::__is_completion(t_[i]))
        cursor_ = i;
      const std::string_view text = std::meta::stringize(t_[i]);
      const char c = text.size() == 1 ? text[0] : '\0';
      if (c == '(' || c == '[' || c == '{')
        ++depth;
      else if (c == ')' || c == ']' || c == '}')
        --depth;
      else if (c == ',' && depth == 0)
        commas_.push_back(i);
    }
    key_end_ = commas_.empty() ? n_ : commas_[0];
  }

  // The key: names joined by '.', before the first comma. False after an error.
  consteval bool read_key() {
    if (key_end_ == 0) {
      error(t_[0], "expected a key segment");
      return false;
    }
    std::size_t i = 0;
    for (;;) {
      if (i >= key_end_ || !(macro_kit::is_name(t_[i]) || i == cursor_)) {
        error(t_[i < key_end_ ? i : key_end_ - 1], "expected a key segment");
        return false;
      }
      if (i != cursor_)
        (void)mx::__role(t_[i], mx::__semantic_token_kind::enum_constant, 0);
      if (i != 0)
        key_ += '.';
      key_ += text_of(i);
      key_last_ = i;
      ++i;
      if (i == key_end_)
        return true;
      if (text_of(i) == ".") {
        ++i;
        continue;
      }
      if (text_of(i)[0] == '.') // .404 is one number
        error(t_[i], "expected a key segment");
      else
        error(t_[i], "expected '.' or ',' after a message key");
      return false;
    }
  }

  // The arguments, after the key.
  consteval void read_arguments() {
    for (std::size_t k = 0; k < commas_.size(); ++k) {
      const std::size_t start = commas_[k] + 1;
      const std::size_t end = k + 1 < commas_.size() ? commas_[k + 1] : n_;
      if (start == end) {
        if (end < n_)
          error(t_[end], "expected an argument before ','");
        else
          error(t_[commas_[k]], "expected an argument after ','");
        continue;
      }
      read_argument(commas_[k], start, end);
    }
  }

  consteval void read_argument(std::size_t comma, std::size_t start, std::size_t end) {
    const bool named = end - start >= 2 && std::meta::token_kind_of(t_[start]) == std::meta::token_kind::identifier &&
                       text_of(start + 1) == "=";
    if (!named) {
      error(t_[start], "expected an argument written 'name = expression'");
      return;
    }
    (void)mx::__role(t_[start], mx::__semantic_token_kind::parameter, 0);
    if (end - start == 2) {
      error(t_[start + 1], "expected an expression after '='");
      invalid_.push_back(std::meta::stringize(t_[start]));
      return;
    }
    const std::string_view name = std::meta::stringize(t_[start]);
    for (const argument& other : arguments_) {
      if (other.text != name)
        continue;
      error(t_[start], "argument '" + std::string(name) + "' given twice");
      if (!completing_)
        (void)mx::__note(t_[other.name], "first given here");
      return;
    }
    arguments_.push_back({start, start + 2, end - 1, comma, name});
  }

  // ---------------------------------------------------------------- lookup ----

  consteval const entry* find() const {
    const std::string_view key = key_;
    for (const entry& e : messages_)
      if (e.key == key)
        return &e;
    return nullptr;
  }

  // An unknown key; the nearest key, when one is near, as a fix-it.
  consteval void unknown_key() {
    std::vector<std::string_view> keys;
    for (const entry& e : messages_)
      keys.push_back(e.key);
    const std::string_view near = macro_kit::closest(key_, keys);
    std::string message = "unknown message key '" + key_ + "'";
    if (near.empty()) {
      key_error(message);
      return;
    }
    message += "; did you mean '" + std::string(near) + "'?";
    key_error(message, mx::__replace(t_[0], t_[key_last_], near));
  }

  // ------------------------------------------------------------- rewriting ----

  // The text with each {name} as {index}, marking the arguments used and
  // reporting the placeholders no argument supplies.
  consteval void rewrite(const entry& e) {
    // The key's hover text: the message, as written (also when an argument is
    // missing below).
    (void)mx::__hover(t_[0], t_[key_last_], e.text);
    const std::string_view text = e.text;
    const std::size_t n = text.size();
    std::vector<std::string_view> missing;
    std::size_t i = 0;
    while (i < n) {
      std::size_t run = i;
      while (i < n && text[i] != '{' && text[i] != '}')
        ++i;
      rewritten_ += text.substr(run, i - run);
      if (i >= n)
        break;
      if (i + 1 < n && text[i + 1] == text[i]) {
        rewritten_ += text.substr(i, 2);
        i += 2;
        continue;
      }
      const std::size_t close = text[i] == '{' ? text.find('}', i + 1) : std::string_view::npos;
      const std::string_view name = close == std::string_view::npos ? std::string_view() : text.substr(i + 1, close - i - 1);
      if (!is_identifier(name)) {
        key_error("malformed placeholder in message '" + key_ + "'");
        return;
      }
      rewritten_ += '{';
      std::size_t index = arguments_.size();
      for (std::size_t k = 0; k < arguments_.size(); ++k) {
        if (arguments_[k].text == name) {
          arguments_[k].used = true;
          index = k;
          break;
        }
      }
      if (index == arguments_.size()) {
        bool seen = false;
        for (std::string_view m : missing)
          seen = seen || m == name;
        for (std::string_view m : invalid_)
          seen = seen || m == name;
        if (!seen)
          missing.push_back(name);
        index = 0;
      }
      rewritten_ += std::to_string(index);
      rewritten_ += '}';
      i = close + 1;
    }
    for (std::string_view name : missing)
      report_missing(name);
  }

  // A placeholder no argument supplies: the fix-it inserts the argument after
  // the last one (or after the key).
  consteval void report_missing(std::string_view name) {
    std::size_t anchor = n_ - 1;
    if (anchor > key_last_ && text_of(anchor) == ",")
      --anchor;
    const std::string insertion = ", " + std::string(name) + " = ";
    key_error("missing argument '" + std::string(name) + "' for '" + key_ + "'", mx::__insert_after(t_[anchor], insertion));
  }

  // An argument no placeholder uses is a warning, with a fix-it that removes
  // it with the comma before it.
  consteval void report_unused() {
    if (completing_)
      return;
    for (const argument& a : arguments_)
      if (!a.used)
        (void)mx::__warning(t_[a.name],
                            "argument '" + std::string(a.text) + "' is not used by '" + key_ + "'",
                            mx::__remove(t_[a.comma], t_[a.last]));
  }

  // ------------------------------------------------------------ completion ----

  // The segments that can follow the segments written before the cursor.
  consteval void offer_segments() {
    std::vector<std::string_view> before;
    for (std::size_t i = 0; i < cursor_; i += 2) {
      if (!macro_kit::is_name(t_[i]) || i + 1 >= cursor_ || text_of(i + 1) != ".")
        return;
      before.push_back(std::meta::stringize(t_[i]));
    }
    std::vector<candidate> found;
    for (const entry& e : messages_) {
      std::string_view rest = e.key;
      bool match = true;
      for (std::string_view segment : before) {
        const std::size_t dot = rest.find('.');
        if (rest.substr(0, dot) != segment || dot == std::string_view::npos) {
          match = false;
          break;
        }
        rest.remove_prefix(dot + 1);
      }
      if (!match)
        continue;
      const std::size_t dot = rest.find('.');
      const std::string_view segment = rest.substr(0, dot);
      const bool ends_key = dot == std::string_view::npos;
      bool seen = false;
      for (candidate& c : found) {
        if (c.segment == segment) {
          seen = true;
          if (ends_key && !c.ends_key) {
            c.ends_key = true;
            c.text = e.text;
          }
        }
      }
      if (!seen)
        found.push_back({segment, ends_key ? e.text : std::string_view(), ends_key});
    }
    for (const candidate& c : found)
      (void)mx::__complete(t_[cursor_], c.segment, c.segment, mx::__completion_kind::value,
                           c.ends_key ? "message" : "message group", c.text);
  }

};

} // namespace detail
} // namespace i18n

// (A default argument: without one, tr!<messages>() is refused before the
// macro runs, as "no matching function".)
template <const auto& Catalog>
__macro tr(std::meta::token_sequence ts = ^^{}) {
  if (ts.empty()) {
    std::constexpr_error_str("tr", "tr! expects a message key");
    return ^^{ ::std::string{} };
  }
  i18n::detail::translation parse(std::span<const i18n::entry>(Catalog.begin(), Catalog.size()), ts);
  parse.parse();
  // While completing, an input that did not resolve expands to what the
  // user's C++ in it needs, and nothing else.
  if (parse.failed() && parse.completing()) {
    const std::meta::token_sequence arguments = parse.call_arguments();
    return ^^{ ::std::format("" \(arguments)) };
  }
  if (parse.failed())
    return ^^{ ::std::string{} };
  const std::meta::token_sequence format = parse.format_literal();
  const std::meta::token_sequence arguments = parse.call_arguments();
  return ^^{ ::std::format(\(format) \(arguments)) };
}

#endif // TR_H
