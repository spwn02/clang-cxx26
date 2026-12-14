// json!: JSON-like tokens become a typed C++ value.
//
//   auto cfg = json!({ "port": 8080, "hosts": ["alpha", "beta"],
//                      "tls": { "enabled": true, "cert": cert_path },
//                      "content-type": "text/html" });
//   cfg.port            // std::int64_t
//   cfg.hosts           // std::array<std::string_view, 2>
//   cfg.tls.cert        // std::string (the type of the expression cert_path)
//   cfg.content_type    // std::string_view
//   json_lib::dump(cfg) // {"port":8080,"hosts":["alpha","beta"],...}
//
// The top level is an object {...} or an array [...]. A value is
//   integer literal   -> std::int64_t       floating literal -> double
//   string literal    -> std::string_view   true / false     -> bool
//   null              -> std::nullptr_t
//   object            -> a struct generated for this invocation, one member
//                        per key in order; '-' and ' ' in a key become '_'
//   array             -> std::array<T, N> when every element has the one
//                        type T, else std::tuple<...> (an array of objects is
//                        always a tuple, an empty array is std::tuple<>)
//   anything else     -> a C++ expression, up to the next ',' outside
//                        brackets; the member type is
//                        std::decay_t<decltype((expression))>.
// A '-' before a number is part of it. A comma inside a template argument
// list of an expression (not in parentheses) splits it: wrap it in
// parentheses. A nested json! or a lambda in a value fails (with conversion
// and annotation errors): the value is spliced twice, as the operand of
// decltype and as the initializer (see below).
//
// Every member carries [[=json_lib::key{"<original key>"}]], and json_lib::dump
// writes any such value as compact JSON by reflection over its members.
//
// The expansion is a do expression: an alias for the type of each expression
// value, the generated structs (nested ones first), then the value. A user
// expression is spliced in parentheses (as the operand of decltype and as the
// initializer), so it keeps its own location. A key becomes a member through
// std::meta::id, so the member's name has the location of the generated code,
// not of the key.

#ifndef JSON_H
#define JSON_H

#include <meta>
#include <__meta/token_locations.h>

#include <array>
#include <concepts>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <debugging>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

#include "macro_kit.h"

namespace json_lib {

// The original key of a member, as written in the invocation.
struct key {
  std::string_view name;
};

// The type of an array: std::array when every element has one type,
// otherwise std::tuple.
template <class... Ts>
struct list_of {
  using type = std::tuple<Ts...>;
};
template <class T, class... Ts>
  requires(std::same_as<T, Ts> && ...)
struct list_of<T, Ts...> {
  using type = std::array<T, 1 + sizeof...(Ts)>;
};
template <class... Ts>
using list_t = typename list_of<Ts...>::type;

namespace detail {

// "text" with '"', '\' and control characters escaped (the last as \u00XX).
inline void write_string(std::string& out, std::string_view text) {
  out += '"';
  for (char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      out += std::format("\\u{:04x}", static_cast<unsigned>(c));
    } else {
      out += c;
    }
  }
  out += '"';
}

template <class T>
void write(std::string& out, const T& value);

// The key of a member: its annotation when it has one, else its name.
template <std::meta::info M>
constexpr std::string_view key_of() {
  constexpr auto annotations = std::define_static_array(std::meta::annotations_of_with_type(M, ^^key));
  if constexpr (annotations.size() == 1)
    return std::meta::extract<key>(annotations[0]).name;
  else
    return std::meta::identifier_of(M);
}

template <class T>
void write(std::string& out, const T& value) {
  if constexpr (std::is_same_v<T, bool>) {
    out += value ? "true" : "false";
  } else if constexpr (std::is_same_v<T, std::nullptr_t>) {
    out += "null";
  } else if constexpr (std::is_integral_v<T>) {
    out += std::format("{}", value);
  } else if constexpr (std::is_floating_point_v<T>) {
    out += std::isfinite(value) ? std::format("{}", value) : std::string("null");
  } else if constexpr (std::is_convertible_v<const T&, std::string_view>) {
    write_string(out, value);
  } else if constexpr (requires { std::tuple_size<T>::value; }) {
    out += '[';
    const char* separator = "";
    std::apply(
        [&](const auto&... element) {
          ((out += separator, write(out, element), separator = ","), ...);
        },
        value);
    out += ']';
  } else {
    out += '{';
    const char* separator = "";
    template for (constexpr std::meta::info member :
                  std::define_static_array(std::meta::nonstatic_data_members_of(
                      ^^T, std::meta::access_context::unchecked()))) {
      out += separator;
      separator = ",";
      write_string(out, key_of<member>());
      out += ':';
      write(out, value.[:member:]);
    }
    out += '}';
  }
}

} // namespace detail

// The compact JSON text of a value made by json! (or any aggregate of such
// values, bools, numbers, strings, std::array and std::tuple).
template <class T>
std::string dump(const T& value) {
  std::string out;
  detail::write(out, value);
  return out;
}

namespace detail {

namespace mx = std::meta::__x;
using std::meta::token;
using std::meta::token_sequence;

// ----------------------------------------------------------- member names ----

// The member a key becomes: '-' and ' ' turned into '_' (`renamed` says
// whether there were any). nullopt when the result is not usable as a member
// name: not an ASCII identifier, a C++ keyword, or a reserved identifier
// (leading "__", or '_' and a capital). Written with plain character tests:
// a large input has many keys, and the evaluator pays for every call.
consteval std::optional<std::string> member_name(std::string_view key_text, bool& renamed) {
  renamed = false;
  if (key_text.empty() || (key_text[0] >= '0' && key_text[0] <= '9'))
    return std::nullopt;
  std::string name(key_text);
  for (char& c : name) {
    if (c == '-' || c == ' ') {
      c = '_';
      renamed = true;
    } else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) {
      return std::nullopt;
    }
  }
  if (name[0] == '_' && name.size() > 1 && (name[1] == '_' || (name[1] >= 'A' && name[1] <= 'Z')))
    return std::nullopt;
  if (std::meta::token_kind_of(std::meta::tokenize(name)[0]) != std::meta::token_kind::identifier)
    return std::nullopt;
  return name;
}

// -------------------------------------------------------------- the parse ----

// A parsed value: the tokens of its C++ type and of an expression of it.
struct value {
  token_sequence type;
  token_sequence init;
  bool is_object = false;
};

// The keys already read in the current object, by a 64-bit hash of the text:
// comparing strings costs the evaluator much more than comparing integers,
// and a large input has many keys. (Two different keys with one hash would
// be taken for a duplicate or a clash of members; they are 64 bits apart.)
// A key is kept as its token; by_member holds only the keys whose member
// differs from the key.
struct seen_keys {
  std::map<std::uint64_t, token> by_key;
  std::map<std::uint64_t, token> by_member;
};

consteval std::uint64_t hash_of(std::string_view text) {
  std::uint64_t h = 14695981039346656037ull;
  for (char c : text)
    h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
  return h;
}

// The parse of one invocation, which also writes the code it expands to.
// Each function reports its own errors, at the token at fault, and goes on,
// so that every error is reported at once; `failed()` says whether any was.
// While the editor is completing nothing is reported (an unfinished input is
// not an error), and a failed parse expands to nothing useful.
class parser {
public:
  consteval explicit parser(std::meta::token_sequence ts)
      : ts_(ts), t_(ts.begin(), ts.size()), n_(ts.size()), match_(ts.size(), ts.size()), punct_(ts.size(), '\0') {
    std::vector<std::size_t> open;
    for (std::size_t i = 0; i < n_; ++i) {
      const std::string_view text = std::meta::stringize(t_[i]);
      const char c = text.size() == 1 ? text[0] : '\0';
      punct_[i] = c;
      if (c == '{' || c == '[' || c == '(') {
        open.push_back(i);
      } else if ((c == '}' || c == ']' || c == ')') && !open.empty()) {
        match_[open.back()] = i;
        open.pop_back();
      }
      completing_ = completing_ || mx::__is_completion(t_[i]);
    }
  }

  // The whole input: one object or array. The aliases and structs it
  // needs are in aliases() and structs(), the value in the result.
  consteval value parse() {
    if (!is(0, '{') && !is(0, '[')) {
      report_error(t_[0], "json! expects an object or an array");
      return {};
    }
    value v = is(0, '{') ? parse_object(0) : parse_array(0);
    if (match_[0] + 1 < n_)
      report_error(t_[match_[0] + 1], "unexpected tokens after the value");
    return v;
  }

  consteval bool failed() const { return failed_; }
  consteval bool completing() const { return completing_; }
  consteval const token_sequence& aliases() const { return aliases_; }
  consteval const token_sequence& structs() const { return structs_; }

  // The recovery of a failed invocation: a void do expression with every
  // value expression, nested ones included, each once and in order and each a
  // statement of its own (a value with an error drops only its own
  // statement). It has no type of its own: the result type of json! is not
  // fixed, and a guess would be checked against.
  consteval token_sequence recovery() const {
    const token_sequence values = values_;
    return ^^{ do { \(values) } };
  }

private:
  token_sequence ts_;
  std::span<const token> t_;
  std::size_t n_;
  bool completing_ = false;
  std::vector<std::size_t> match_; // for each bracket, the index of its partner
  std::string punct_; // the character of a one-character token, else 0
  token_sequence aliases_; // the type of each expression value
  token_sequence structs_; // the struct declarations, nested ones first
  token_sequence values_;  // (void)(<value>); for each expression value, in order
  std::size_t expressions_ = 0;
  std::size_t objects_ = 0;
  bool failed_ = false;

  // ---------------------------------------------------------- diagnostics ----

  consteval void report_error(token at, std::string message, mx::__diagnostic_fixit fix = {}) {
    failed_ = true;
    if (!completing_)
      (void)mx::__error(at, message, fix);
  }

  consteval void report_note(token at, std::string message) {
    if (!completing_)
      (void)mx::__note(at, message);
  }

  consteval void report_trailing_comma(std::size_t comma) {
    if (!completing_)
      (void)mx::__warning(t_[comma], "trailing comma is not allowed in JSON",
                          mx::__remove(t_[comma], t_[comma]));
  }

  // ------------------------------------------------------------ brackets ----

  // Token i is the one-character punctuation c. (Compared by this table: the
  // evaluator pays for every string comparison, and a large input has many
  // tokens.)
  consteval std::string_view spelling(std::size_t i) const { return std::meta::stringize(t_[i]); }
  consteval bool is(std::size_t i, char c) const { return punct_[i] == c; }
  consteval bool is_open(std::size_t i) const { return is(i, '{') || is(i, '[') || is(i, '('); }
  consteval bool is_close(std::size_t i) const { return is(i, '}') || is(i, ']') || is(i, ')'); }

  // The end of the value that starts at i: the next ',' outside brackets, or
  // limit.
  consteval std::size_t value_end(std::size_t i, std::size_t limit) const {
    while (i < limit && !is(i, ','))
      i = is_open(i) ? match_[i] + 1 : i + 1;
    return i;
  }

  // -------------------------------------------------------------- values ----

  // The value in tokens [i, end).
  consteval value parse_value(std::size_t i, std::size_t end) {
    if (is(i, '{') && match_[i] + 1 == end)
      return parse_object(i);
    if (is(i, '[') && match_[i] + 1 == end)
      return parse_array(i);
    if (std::optional<value> literal = literal_value(i, end))
      return std::move(*literal);
    return expression_value(i, end);
  }

  // ------------------------------------------------------ type inference ----

  // A number is one role, with its '-' when it has one that touches it.
  consteval void number_role(bool negative, std::size_t i, token t) const {
    if (negative && macro_kit::touching(t_[i], t))
      (void)mx::__role(t_[i], t, mx::__semantic_token_kind::number);
    else
      (void)mx::__role(t, mx::__semantic_token_kind::number);
  }

  // A literal (a string, a number with an optional '-', true, false, null)
  // that fills [i, end) by itself.
  consteval std::optional<value> literal_value(std::size_t i, std::size_t end) const {
    const bool negative = is(i, '-') && end - i == 2;
    const token t = t_[negative ? i + 1 : i];
    if (end - i != (negative ? 2u : 1u))
      return std::nullopt;
    // (Only the first character is looked at before the costly checks of a
    // literal's text: a large input has many values.)
    const char first = spelling(negative ? i + 1 : i)[0];
    if (!negative && first == 't' && spelling(i) == "true") {
      (void)mx::__role(t, mx::__semantic_token_kind::keyword);
      return value{^^{ bool }, ^^{ bool{\(t)} }};
    }
    if (!negative && first == 'f' && spelling(i) == "false") {
      (void)mx::__role(t, mx::__semantic_token_kind::keyword);
      return value{^^{ bool }, ^^{ bool{\(t)} }};
    }
    if (!negative && first == 'n' && spelling(i) == "null") {
      (void)mx::__role(t, mx::__semantic_token_kind::keyword);
      return value{^^{ ::std::nullptr_t }, ^^{ ::std::nullptr_t{} }};
    }
    if (!negative && (first == '"' || first == 'R' || first == 'u' || first == 'U' || first == 'L') &&
        macro_kit::string_value(t)) {
      (void)mx::__role(t, mx::__semantic_token_kind::string);
      return value{^^{ ::std::string_view }, ^^{ ::std::string_view{\(t)} }};
    }
    if (first < '0' || first > '9')
      return std::nullopt;
    if (macro_kit::integer_value(t)) {
      number_role(negative, i, t);
      if (negative)
        return value{^^{ ::std::int64_t }, ^^{ ::std::int64_t{-\(t)} }};
      return value{^^{ ::std::int64_t }, ^^{ ::std::int64_t{\(t)} }};
    }
    if (macro_kit::number_value(t)) {
      number_role(negative, i, t);
      if (negative)
        return value{^^{ double }, ^^{ double{-\(t)} }};
      return value{^^{ double }, ^^{ double{\(t)} }};
    }
    return std::nullopt;
  }

  // Anything else is a C++ expression of the user's.
  // Its type is an alias declared first in the expansion (ahead of every
  // struct): an editor completing inside the expression then finds it where
  // ordinary code completion works, not in a member declaration.
  consteval value expression_value(std::size_t i, std::size_t end) {
    const token_sequence expression = ts_.subseq(i, end - i);
    const token alias = std::meta::id("json_type_", expressions_++);
    aliases_ += ^^{ using \(alias) = ::std::decay_t<decltype((\(expression)))>; };
    values_ += ^^{ (void)(\(expression)); };
    return {^^{ \(alias) }, ^^{ (\(expression)) }};
  }

  // ------------------------------------------------------- objects, arrays ----

  // The object whose '{' is token open: a struct, declared before use.
  consteval value parse_object(std::size_t open) {
    const std::size_t close = match_[open];
    const token name = std::meta::id("json_object_", objects_++);
    token_sequence members; // the member declarations
    token_sequence inits;   // their initializers, in order
    seen_keys seen;
    std::size_t i = open + 1;
    while (i < close) {
      const std::size_t key_at = i++;
      std::optional<std::string> member = read_key(key_at, seen);
      std::size_t colon = key_at;
      if (i < close && is(i, ':')) {
        colon = i++;
      } else {
        report_error(t_[key_at], "expected ':' after key", mx::__insert_after(t_[key_at], ":"));
      }
      const std::size_t end = value_end(i, close);
      if (i == end) {
        if (colon != key_at)
          report_error(t_[colon], "expected a value after ':'");
      } else {
        value v = parse_value(i, end);
        if (member)
          declare_member(t_[key_at], *member, v, members, inits);
      }
      i = end;
      if (i < close) {
        const std::size_t comma = i++;
        if (i == close)
          report_trailing_comma(comma);
      }
    }
    structs_ += ^^{ struct \(name) { \(members) }; };
    return {^^{ \(name) }, ^^{ \(name){ \(inits) } }, true};
  }

  // The array whose '[' is token open.
  consteval value parse_array(std::size_t open) {
    const std::size_t close = match_[open];
    token_sequence types;
    token_sequence inits;
    std::size_t count = 0;
    bool any_object = false;
    std::size_t i = open + 1;
    while (i < close) {
      const std::size_t end = value_end(i, close);
      if (i == end) {
        report_error(t_[i], "expected a value");
        ++i;
        continue;
      }
      value v = parse_value(i, end);
      if (count++ != 0)
        types += ^^{ , };
      types += v.type;
      inits += ^^{ \(v.init), };
      any_object = any_object || v.is_object;
      i = end;
      if (i < close) {
        const std::size_t comma = i++;
        if (i == close)
          report_trailing_comma(comma);
      }
    }
    const token_sequence type = any_object || count == 0 ? ^^{ ::std::tuple<\(types)> }
                                                         : ^^{ ::json_lib::list_t<\(types)> };
    return {type, ^^{ \(type){ \(inits) } }, false};
  }

  // ----------------------------------------------------------------- keys ----

  // Reads the key at token at: a string literal naming a member nothing else
  // names. Returns the member's name (and records the key in seen), or
  // nullopt after reporting why not.
  consteval std::optional<std::string> read_key(std::size_t at, seen_keys& seen) {
    // The text of the key: for a plain "..." with no escapes, the spelling
    // itself (no copy), else the decoded string literal.
    const std::string_view spelled = spelling(at);
    std::optional<std::string> decoded;
    std::string_view key;
    if (spelled.size() >= 2 && spelled.front() == '"' && spelled.find('\\') == std::string_view::npos) {
      key = spelled.substr(1, spelled.size() - 2);
    } else if ((decoded = macro_kit::string_value(t_[at]))) {
      key = *decoded;
    } else {
      mx::__diagnostic_fixit fix{};
      if (macro_kit::is_name(t_[at]))
        fix = mx::__replace(t_[at], t_[at], std::define_static_string(macro_kit::quote(spelled)));
      report_error(t_[at], "object key must be a string literal", fix);
      return std::nullopt;
    }
    bool renamed = false;
    std::optional<std::string> member = member_name(key, renamed);
    if (!member) {
      report_error(t_[at], "key " + macro_kit::quote(key) + " cannot be used as a member name");
      return std::nullopt;
    }
    (void)mx::__role(t_[at], mx::__semantic_token_kind::field,
                     static_cast<unsigned>(mx::__semantic_token_modifier::declaration));
    // A clash of members needs a renamed key among the two; only those are
    // looked up and recorded by member.
    const std::uint64_t key_hash = hash_of(key);
    const std::uint64_t member_hash = renamed ? hash_of(*member) : key_hash;
    if (auto same = seen.by_key.find(key_hash); same != seen.by_key.end()) {
      report_error(t_[at], "duplicate key " + macro_kit::quote(key));
      report_note(same->second, "first defined here");
      return std::nullopt;
    }
    auto clash = seen.by_member.find(member_hash);
    token other;
    bool clashes = clash != seen.by_member.end();
    if (clashes) {
      other = clash->second;
    } else if (renamed) {
      auto plain = seen.by_key.find(member_hash);
      clashes = plain != seen.by_key.end();
      if (clashes)
        other = plain->second;
    }
    if (clashes) {
      report_error(t_[at], "keys " + macro_kit::quote(macro_kit::string_value(other).value_or("")) + " and " +
                               macro_kit::quote(key) + " both map to member '" + *member + "'");
      report_note(other, "other key here");
      return std::nullopt;
    }
    seen.by_key.emplace(key_hash, t_[at]);
    if (renamed)
      seen.by_member.emplace(member_hash, t_[at]);
    return member;
  }

  // ------------------------------------------------------ code generation ----

  // `[[=key{"original"}]] type member;` and the member's initializer.
  consteval void declare_member(token key_token, const std::string& member, const value& v,
                                token_sequence& members, token_sequence& inits) const {
    const token name = std::meta::id(member);
    const token_sequence type = v.type;
    members += ^^{ [[=::json_lib::key{::std::define_static_string(\(key_token))}]] \(type) \(name); };
    inits += ^^{ \(v.init), };
  }
};

} // namespace detail
} // namespace json_lib

// (A default argument: without one, json!() is refused before the macro runs,
// as "no matching function".)
__macro json(std::meta::token_sequence ts = ^^{}) {
  namespace mx = std::meta::__x;
  if (ts.empty()) {
    std::constexpr_error_str("json", "json! expects an object or an array");
    return ^^{ 0 };
  }
  json_lib::detail::parser parse(ts);
  const json_lib::detail::value result = parse.parse();
  if (parse.failed()) {
    if (!parse.completing())
      (void)mx::__recover(parse.recovery());
    return ^^{ 0 };
  }
  const std::meta::token_sequence aliases = parse.aliases();
  const std::meta::token_sequence structs = parse.structs();
  const std::meta::token_sequence init = result.init;
  return ^^{ do {
    \(aliases)
    \(structs)
    do_return \(init);
  } };
}

#endif // JSON_H
