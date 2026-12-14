// bitflags!: a declaration macro that defines a flag-set type.
//
//   bitflags!(permissions : std::uint8_t {
//     read = 1 << 0, write = 1 << 1, exec = 1 << 2,
//     all = read | write | exec,
//   });
//
// defines `struct permissions` (usable in constant expressions) with
//   using underlying_type = std::uint8_t;
//   constexpr underlying_type bits() const;
//   constexpr bool contains(permissions) const;
//   constexpr bool empty() const;
//   operators | & ^ (and |= &= ^=), ~ (masked to the union of the declared
//   single-bit flags) and ==,
// the constants permissions::read, permissions::write, ..., and (through one
// std::formatter partial specialization for every such type) a formatter that
// prints the set single-bit flags in
// declaration order joined by " | ", leftover bits as 0x.. hex, and zero as
// "(empty)".
//
// A value expression names earlier flags by their bare names; it is
// evaluated inside the nested struct `permissions::values_`, where each flag
// is a static constexpr of the underlying type. Two static_asserts per flag
// (value fits the underlying type; a single-bit value is not already taken)
// start with the user's value tokens, so the compiler reports them there.
// Besides the earlier flags, a value sees the members of the type declared
// before values_ (underlying_type, bits, contains, empty) and the running
// masks bitflags_mask_<n>_, named so that they do not hide a user's own name
// (an outer mask_2 stays the user's). The generated code names its helpers
// as ::bitflags_lib::..., so a user's bitflags_lib in an enclosing namespace
// does not capture them.
//
// Use it at namespace scope, after #include <bitflags.h>. A flag must not be
// named like a member of the generated type (bits, bits_, contains, empty,
// underlying_type, values_, mask, table, bitflags_mask_<n>_). A comma inside
// a template argument list of a value (not in parentheses) splits the flag;
// wrap it in parentheses.
//
// After an error the macro reports (a duplicate flag, a missing '=' or value),
// the type is still defined, from the flags without one (a flag whose value
// names a flag left out is left out too), so the code that uses it reports
// nothing more.

#ifndef BITFLAGS_H
#define BITFLAGS_H

#include <meta>
#include <__meta/token_locations.h>

#include <algorithm>
#include <cstddef>
#include <map>
#include <concepts>
#include <cstdint>
#include <debugging>
#include <format>
#include <string>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "macro_kit.h"

namespace bitflags_lib {

// The flag table of a generated std::formatter: a name and its bits.
template <class U>
struct entry {
  std::string_view name;
  U bits;
};

template <class T>
constexpr bool is_single_bit(T v) {
  return v > 0 && (v & (v - 1)) == 0;
}

// Does the value fit the underlying type U?
template <class U, class T>
constexpr bool fits(T v) {
  return std::in_range<U>(v);
}

// A flag value that is not a single bit, or a single bit not yet in mask.
template <class T, class U>
constexpr bool is_new_flag(T v, U mask) {
  // (Both as unsigned: v may be an int and mask unsigned.)
  auto bits = static_cast<unsigned long long>(v);
  return !is_single_bit(v) || (bits & static_cast<unsigned long long>(mask)) != bits;
}

// The value itself when it fits U, else a value that differs from it.
template <class U, class T>
constexpr T if_fits(T v) {
  return fits<U>(v) ? v : static_cast<T>(~v);
}

// The value itself when it is a new flag, else a value that differs from it.
template <class T, class U>
constexpr T if_new_flag(T v, U mask) {
  return is_new_flag(v, mask) ? v : static_cast<T>(~v);
}

// "read | exec", "read | 0x80", "0x80", or "(empty)".
template <class Out, class U, std::size_t N>
Out write(Out out, U bits, const entry<U> (&table)[N]) {
  using W = std::make_unsigned_t<U>;
  unsigned long long value = static_cast<W>(bits);
  unsigned long long covered = 0;
  std::string text;
  auto separate = [&] {
    if (!text.empty())
      text += " | ";
  };
  for (const entry<U>& e : table) {
    unsigned long long eb = static_cast<W>(e.bits);
    if (is_single_bit(eb) && (value & eb) == eb) {
      separate();
      text += e.name;
      covered |= eb;
    }
  }
  if (unsigned long long left = value & ~covered) {
    separate();
    text += "0x";
    std::string digits;
    for (; left != 0; left >>= 4)
      digits += "0123456789abcdef"[left & 0xf];
    text.append(digits.rbegin(), digits.rend());
  }
  if (text.empty())
    text = "(empty)";
  return std::copy(text.begin(), text.end(), out);
}

namespace detail {

namespace mx = std::meta::__x;

struct flag {
  std::meta::token name;
  std::string_view spelling;
  std::meta::token_sequence value;
  bool loose; // the value holds an operator that binds looser than '=='
  std::size_t first_value; // the value is the tokens [first_value, end_value)
  std::size_t end_value;
};


enum token_class : unsigned char { plain, opening, closing, comma, loose };

// How a token matters to the parser: a bracket, a comma, or an operator that
// binds looser than '=='. (Classified once per token: the evaluator charges
// a step for every character compared.)
consteval token_class classify(std::string_view s) {
  if (s.size() == 1) {
    switch (s[0]) {
    case '{': case '(': case '[': return opening;
    case '}': case ')': case ']': return closing;
    case ',': return comma;
    case '|': case '&': case '^': case '?': case '=': return loose;
    default: return plain;
    }
  }
  if (s.size() == 2 && ((s[0] == s[1] && (s[0] == '&' || s[0] == '|')) ||
                        (s[1] == '=' && (s[0] == '|' || s[0] == '&' || s[0] == '^' ||
                                         s[0] == '+' || s[0] == '-' || s[0] == '*' ||
                                         s[0] == '/' || s[0] == '%'))))
    return loose;
  if (s == "<<=" || s == ">>=")
    return loose;
  return plain;
}

} // namespace detail

// A type bitflags! defined: it carries its flag table.
template <class T>
concept flag_set = requires(const T& t) {
  typename T::underlying_type;
  { t.bits() } -> std::same_as<typename T::underlying_type>;
  T::values_::table;
};

} // namespace bitflags_lib

// One formatter for every bitflags! type. (Not one explicit specialization
// per type: that must be declared in a namespace enclosing std, so it could
// not be emitted for a type declared in a user namespace.) It depends on the
// program-defined flag types through the concept.
template <bitflags_lib::flag_set T>
struct std::formatter<T, char> {
  constexpr auto parse(std::format_parse_context& c) { return c.begin(); }
  template <class FormatContext>
  auto format(T flags, FormatContext& ctx) const {
    return bitflags_lib::write(ctx.out(), flags.bits(), T::values_::table);
  }
};

// (A default argument: without one, bitflags!() is refused before the macro
// runs, as "no matching function".)
__macro bitflags(std::meta::token_sequence ts = ^^{}) {
  namespace mx = std::meta::__x;
  using std::meta::token;
  using std::meta::token_sequence;
  using bitflags_lib::detail::flag;
  
  if (ts.empty()) {
    std::constexpr_error_str("bitflags", "bitflags! needs 'Name : Type { flag = value, ... }'");
    return ^^{};
  }
  const bool completing = macro_kit::completing(ts);
  bool failed = false;
  auto fail = [&](token t, std::string_view message, mx::__diagnostic_fixit fix = {}) {
    failed = true;
    if (!completing)
      (void)mx::__error(t, message, fix);
  };

  // The tokens and their spellings, taken once (each is a compiler call).
  const std::size_t n = ts.size();
  std::span<const token> t(ts.begin(), n);
  std::vector<std::string_view> sp;
  sp.reserve(n);
  for (std::size_t i = 0; i < n; ++i)
    sp.push_back(std::meta::stringize(t[i]));
  std::vector<bitflags_lib::detail::token_class> cls;
  cls.reserve(n);
  for (std::size_t i = 0; i < n; ++i)
    cls.push_back(bitflags_lib::detail::classify(sp[i]));
  using bitflags_lib::detail::opening;
  using bitflags_lib::detail::closing;
  using bitflags_lib::detail::comma;
  using bitflags_lib::detail::loose;
  auto opens = [&](std::size_t i) { return cls[i] == opening; };
  auto closes = [&](std::size_t i) { return cls[i] == closing; };

  // Name ':' Type '{' flags '}'
  const char* const header = "expected ':' and an underlying type after the name";
  if (!macro_kit::is_name(t[0]) || n < 2 || sp[1] != ":") {
    fail(t[0], header);
    return ^^{};
  }
  std::size_t open = 2;
  while (open < n && sp[open] != "{")
    ++open;
  if (open == 2) {
    fail(t[0], header);
    return ^^{};
  }
  if (open == n) {
    fail(t[n - 1], "expected '{' after the underlying type");
    return ^^{};
  }
  std::size_t close = open;
  for (int depth = 0; close < n; ++close) {
    if (opens(close))
      ++depth;
    else if (closes(close))
      --depth;
    if (depth == 0)
      break;
  }
  if (close + 1 < n)
    fail(t[close + 1], "unexpected tokens after '}'");

  token name = t[0];
  token_sequence utype = ts.subseq(2, open - 2);

  // Is token k of a value that starts at token `from` a name of its own (not a
  // member, after '.', '::' or '->')?
  auto own_name = [&](std::size_t k, std::size_t from) {
    return !(k > from && (sp[k - 1] == "." || sp[k - 1] == "::" || sp[k - 1] == "->"));
  };

  // The flags: name '=' value, separated by commas at depth 0.
  std::vector<flag> flags;
  std::map<std::string_view, token> declared; // flag name -> where it was declared
  // The flags left out for an error of their own. (Not a duplicate: its name
  // stays declared by its first value.)
  std::vector<std::string_view> dropped;
  std::size_t begin = open + 1;
  int depth = 0;
  for (std::size_t i = open + 1; i <= close && i < n; ++i) {
    bool at_end = i == close;
    if (!at_end) {
      if (opens(i))
        ++depth;
      else if (closes(i))
        --depth;
    }
    if (!at_end && !(depth == 0 && cls[i] == comma))
      continue;
    std::size_t first = begin; // the entry is t[first, i)
    begin = i + 1;
    if (first == i) {
      if (!at_end) // a stray comma (a trailing one is fine)
        fail(t[i], "expected a flag name");
      continue;
    }
    token flag_name = t[first];
    if (!macro_kit::is_name(flag_name) ||
        std::meta::token_kind_of(flag_name) != std::meta::token_kind::identifier) {
      fail(flag_name, "expected a flag name");
      continue;
    }
    if (i - first < 2) {
      fail(flag_name, "expected '=' after flag name");
      dropped.push_back(sp[first]);
      continue;
    }
    if (sp[first + 1] != "=") {
      fail(flag_name, "expected '=' after flag name", mx::__insert_after(flag_name, " ="));
      dropped.push_back(sp[first]);
      continue;
    }
    if (i - first < 3) {
      fail(t[first + 1], "expected a value after '='");
      dropped.push_back(sp[first]);
      continue;
    }
    if (auto seen = declared.find(sp[first]); seen != declared.end()) {
      fail(flag_name, "duplicate flag '" + std::string(sp[first]) + "'");
      if (!completing)
        (void)mx::__note(seen->second, "first declared here");
      continue;
    }
    (void)mx::__role(flag_name, mx::__semantic_token_kind::enum_constant,
                     static_cast<unsigned>(mx::__semantic_token_modifier::declaration) |
                         static_cast<unsigned>(mx::__semantic_token_modifier::readonly));
    // An earlier flag named in the value is highlighted as the constant it is.
    for (std::size_t k = first + 2; k < i; ++k)
      if (own_name(k, first + 2) && declared.contains(sp[k]))
        (void)mx::__role(t[k], mx::__semantic_token_kind::enum_constant,
                         static_cast<unsigned>(mx::__semantic_token_modifier::readonly));
    // Does the value hold, outside any brackets, an operator that binds
    // looser than '=='? Then it cannot be the left operand of '=='.
    bool is_loose = false;
    int vdepth = 0;
    for (std::size_t k = first + 2; k < i; ++k) {
      if (opens(k))
        ++vdepth;
      else if (closes(k))
        --vdepth;
      else if (vdepth == 0 && (cls[k] == loose || cls[k] == comma))
        is_loose = true;
    }
    declared.emplace(sp[first], flag_name);
    flags.push_back({flag_name, sp[first], ts.subseq(first + 2, i - first - 2), is_loose, first + 2, i});
  }
  if (failed && completing)
    return ^^{};
  // A flag whose value names a flag left out is left out too, until nothing
  // changes: the type is recovered from the flags without an error, and a value
  // is never guessed.
  for (bool changed = !dropped.empty(); changed;) {
    changed = false;
    for (std::size_t f = 0; f < flags.size() && !changed; ++f) {
      for (std::size_t k = flags[f].first_value; k < flags[f].end_value; ++k) {
        if (!own_name(k, flags[f].first_value) || declared.contains(sp[k]) ||
            std::find(dropped.begin(), dropped.end(), sp[k]) == dropped.end())
          continue;
        dropped.push_back(flags[f].spelling);
        declared.erase(flags[f].spelling);
        flags.erase(flags.begin() + static_cast<std::ptrdiff_t>(f));
        changed = true;
        break;
      }
    }
  }

  // The generated declarations, as quotes with the user's tokens spliced in
  // (building them as text would cost the evaluator a step per character).
  token_sequence values;  // inside values_: each flag, with its two checks
  token_sequence decls;   // inside the class: static const <flag>;
  token_sequence defs;    // after the class: inline constexpr <flag> definitions
  token_sequence entries; // inside values_: the table the formatter prints
  const token_sequence type_name = ^^{ \(name) };
  for (std::size_t i = 0; i < flags.size(); ++i) {
    const flag& f = flags[i];
    const token_sequence V = f.value;
    const token flag_name = f.name;
    const token before = std::meta::id("bitflags_mask_", macro_kit::digits(i), "_");
    const token after = std::meta::id("bitflags_mask_", macro_kit::digits(i + 1), "_");
    const token taken = std::meta::str_lit(
        "flag '" + std::string(f.spelling) + "' has the same value as another single-bit flag");
    // The user's value tokens come first in each condition, so the compiler
    // reports it there. As the left operand of '==' they need no parentheses
    // unless they hold an operator that binds looser; then they are the
    // condition of a '?:' instead (which would warn about a bare '1 << n').
    if (f.loose) {
      values += ^^{
        static_assert(\(V) ? ::bitflags_lib::fits<underlying_type>(\(V)) : ::bitflags_lib::fits<underlying_type>(\(V)),
                      "flag value does not fit in the underlying type");
        static_assert(\(V) ? ::bitflags_lib::is_new_flag(\(V), \(before)) : ::bitflags_lib::is_new_flag(\(V), \(before)),
                      \(taken));
      };
    } else {
      values += ^^{
        static_assert(\(V) == ::bitflags_lib::if_fits<underlying_type>(\(V)),
                      "flag value does not fit in the underlying type");
        static_assert(\(V) == ::bitflags_lib::if_new_flag(\(V), \(before)), \(taken));
      };
    }
    values += ^^{
      static constexpr underlying_type \(flag_name) = static_cast<underlying_type>(\(V));
      static constexpr underlying_type \(after) = static_cast<underlying_type>(
          \(before) | (::bitflags_lib::is_single_bit(\(flag_name)) ? \(flag_name) : underlying_type{}));
    };
    decls += ^^{ static const \(type_name) \(flag_name); };
    defs += ^^{ inline constexpr \(type_name) \(type_name)::\(flag_name){\(type_name)::values_::\(flag_name)}; };
    entries += ^^{ { \(std::meta::str_lit(f.spelling)), \(flag_name) }, };
  }
  const token last_mask = std::meta::id("bitflags_mask_", macro_kit::digits(flags.size()), "_");

  const token_sequence expansion = ^^{
    struct \(name) {
      using underlying_type = \(utype);
      constexpr \(name)() = default;
      constexpr explicit \(name)(underlying_type value_) : bits_(value_) {}
      constexpr underlying_type bits() const { return bits_; }
      constexpr bool contains(\(name) other_) const { return (bits_ & other_.bits_) == other_.bits_; }
      constexpr bool empty() const { return bits_ == 0; }
      friend constexpr \(name) operator|(\(name) lhs_, \(name) rhs_) { return \(name)(static_cast<underlying_type>(lhs_.bits_ | rhs_.bits_)); }
      friend constexpr \(name) operator&(\(name) lhs_, \(name) rhs_) { return \(name)(static_cast<underlying_type>(lhs_.bits_ & rhs_.bits_)); }
      friend constexpr \(name) operator^(\(name) lhs_, \(name) rhs_) { return \(name)(static_cast<underlying_type>(lhs_.bits_ ^ rhs_.bits_)); }
      constexpr \(name)& operator|=(\(name) other_) { bits_ = static_cast<underlying_type>(bits_ | other_.bits_); return *this; }
      constexpr \(name)& operator&=(\(name) other_) { bits_ = static_cast<underlying_type>(bits_ & other_.bits_); return *this; }
      constexpr \(name)& operator^=(\(name) other_) { bits_ = static_cast<underlying_type>(bits_ ^ other_.bits_); return *this; }
      friend constexpr \(name) operator~(\(name) flags_) { return \(name)(static_cast<underlying_type>(~flags_.bits_ & values_::mask)); }
      friend constexpr bool operator==(const \(name)&, const \(name)&) = default;

      // The scope in which a value expression is evaluated.
      struct values_ {
        static constexpr underlying_type bitflags_mask_0_ = 0;
        \(values)
        static constexpr underlying_type mask = \(last_mask);
        static constexpr ::bitflags_lib::entry<underlying_type> table[] = { \(entries) { "", 0 } };
      };

      \(decls)
    private:
      underlying_type bits_{};
    };
    // The flag constants come after the class: a class cannot hold a
    // constexpr member of its own incomplete type.
    \(defs)
  };
  // After an error, the type is recovered from the flags kept above (a
  // duplicate kept its first value), so the code after the invocation sees it.
  if (failed) {
    (void)mx::__recover(expansion);
    return ^^{};
  }
  return expansion;
}

#endif // BITFLAGS_H
