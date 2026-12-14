// args!: a command line written as tokens becomes a struct of the parsed
// values, a parse function and a usage text, built on Lyra.
//
//   #include <lyra/lyra.hpp>
//   #include <args.h>
//
//   args!(cli {
//     -v --verbose             "Print more output";
//     -n --count <N: int> = 3  "How many times";
//     --dry-run                "Do nothing";
//     <input: std::string>     "Input file";
//   });
//   cli::options o = cli::parse(argc, argv);  // o.verbose, o.count, o.dry_run, o.input
//   std::string usage = cli::help();
//
// An entry is `flags [<NAME: type>] [= default] "help";`:
//
//   -x            a short flag; --long-name a long flag (several of each are
//                 allowed, they are the same option)
//   <N: type>     the option takes a value of that type (N is the name Lyra
//                 shows for it in the usage text); without it the option is a
//                 switch, a bool that is false until the flag is given
//   = default     the member's initial value, C++ written after the type
//   <name: type>  alone, with no flags: a positional argument, a member named
//                 `name`
//
// For namespace `ns` the macro defines
//
//   struct options { ... };                      one member per entry
//   options parse(int argc, const char* const* argv);
//   std::string help();
//
// (and make_parser, which builds the Lyra parser both of them use). A member
// is named for the entry's first long flag, with each '-' of it written '_';
// for a positional argument, for its name. `parse` throws std::runtime_error,
// with Lyra's message, when Lyra reports an error (an unknown flag, a value
// that is not of the member's type). The member names in `options` are the
// user's own tokens where the name is one word (--count) and made names where
// it is dashed (--dry-run); the type and the default are the user's tokens
// too, so a mistake in either is a C++ error at it.
//
// Errors are reported at the user's tokens: a flag given twice (with a note at
// the first), a flag with no long name to name its member, a missing help
// string (with the fix that inserts one), a missing ':' or '>'. After an error
// the namespace is still defined, from the entries that could be read (an entry
// whose type or default names the member of one left out is left out too), so
// the code that uses it reports nothing more. While the editor is completing
// nothing is reported, and the types being typed are offered by the compiler.
//
// This header does not include Lyra: the user includes <lyra/lyra.hpp> first.

#ifndef ARGS_H
#define ARGS_H

#include <meta>
#include <__meta/token_locations.h>

#include <cstddef>
#include <debugging>
#include <map>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "macro_kit.h"

namespace args_lib {

namespace mx = std::meta::__x;
using std::meta::token;
using std::meta::token_sequence;

// One flag of an entry: -v, --verbose, --dry-run.
struct flag_spec {
  token first{};        // the '-' or '--'
  token word{};         // the first word of the name (where errors point)
  token last{};         // the last word of the name
  std::string spelling; // "-v", "--dry-run"
  bool is_long = false;
  bool single_word = false;   // a long flag of one word: its token is the member's
  bool duplicate = false;     // given before (in this entry or an earlier one)
};

// One entry of the block.
struct entry_spec {
  std::vector<flag_spec> flags;
  bool typed = false;
  token_sequence type;
  token hint{};             // the NAME of <NAME: type>
  std::string hint_spelling;
  bool has_default = false;
  token_sequence value;
  bool has_help = false;
  token help{};
  bool usable = false;      // enough was read to declare the member
  token member{};           // the declaring token, the user's own where it is one word
  std::string member_spelling;
  bool own_member = false;  // `member` is the user's token
  std::size_t type_first = 0, type_end = 0;   // the type is the tokens [type_first, type_end)
  std::size_t value_first = 0, value_end = 0; // the default is the tokens [value_first, value_end)
};

class parser {
public:
  consteval explicit parser(token_sequence ts)
      : ts_(ts), t_(ts.begin(), ts.size()), n_(ts.size()), completing_(macro_kit::completing(ts)) {
    sp_ = new const char*[n_];
    ch_ = new char[n_];
    kd_ = new std::meta::token_kind[n_];
    gt_ = new unsigned char[n_]();
    gteq_ = new bool[n_]();
    // (Everything the parser compares often is classified once: the
    // evaluator charges a step for every character a comparison reads.)
    for (std::size_t i = 0; i < n_; ++i) {
      sp_[i] = std::meta::stringize(t_[i]);
      kd_[i] = std::meta::token_kind_of(t_[i]);
      const char* s = sp_[i];
      ch_[i] = s[0] != '\0' && s[1] == '\0' ? s[0] : '\0';
      if (s[0] == '-' && s[1] == '-' && s[2] == '\0')
        ch_[i] = dashes;
      if (s[0] == '>') {
        std::size_t n = 0;
        while (s[n] == '>')
          ++n;
        if (s[n] == '\0') {
          gt_[i] = static_cast<unsigned char>(n);
        } else if (s[n] == '=' && s[n + 1] == '\0') {
          gt_[i] = static_cast<unsigned char>(n);
          gteq_[i] = true;
        }
      }
    }
  }

  parser(const parser&) = delete;
  constexpr ~parser() {
    delete[] sp_;
    delete[] ch_;
    delete[] kd_;
    delete[] gt_;
    delete[] gteq_;
  }

  consteval bool failed() const { return failed_; }
  consteval bool completing() const { return completing_; }
  // The input starts with a name and a '{' (so there is a namespace to declare).
  consteval bool named() const { return named_; }

  consteval void read() {
    if (n_ < 2 || kd_[0] != std::meta::token_kind::identifier || ch_[1] != '{') {
      error(t_[0], "args! expects a name and a braced list of options");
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
      error(t_[close + 1], "unexpected tokens after '}'");
    std::size_t begin = 2;
    int depth = 0;
    std::size_t count = 1;
    for (std::size_t i = 2; i < close && i < n_; ++i)
      if (ch_[i] == ';')
        ++count;
    entries_.reserve(count);
    for (std::size_t i = 2; i < close && i < n_; ++i) {
      if (opens(i))
        ++depth;
      else if (closes(i))
        --depth;
      else if (depth == 0 && ch_[i] == ';') {
        read_entry(begin, i, i);
        begin = i + 1;
      }
    }
    if (begin < close) // a last entry with no ';'
      read_entry(begin, close, close);
  }

  // What the macro expands to, after read() found the block valid (or, while
  // completing, for the entries it could read).
  consteval token_sequence expansion() const { return expand(entries_); }

  // The recovery of a failed invocation, after read() reported an error: the
  // expansion of the entries it could read. A flag given twice is kept where it
  // was first given: an entry that repeats it keeps its other flags, or is
  // left out when no long flag is left to name its member. (An entry with no
  // help string was read with an empty one; a malformed entry was not read.)
  // An entry whose type or default names the member of an entry left out is
  // left out too, until nothing changes: a value is never guessed.
  consteval token_sequence recovery() const {
    std::vector<entry_spec> entries;
    std::vector<std::string> dropped = dropped_;
    for (const entry_spec& e : entries_) {
      entry_spec kept = e;
      if (!e.flags.empty()) {
        kept.flags.clear();
        for (const flag_spec& f : e.flags)
          if (!f.duplicate)
            kept.flags.push_back(f);
        if (!name_member(kept)) {
          dropped.push_back(e.member_spelling);
          continue;
        }
      }
      kept.usable = true;
      entries.push_back(std::move(kept));
    }
    for (bool changed = !dropped.empty(); changed;) {
      changed = false;
      for (std::size_t k = 0; k < entries.size() && !changed; ++k) {
        if (!names_left_out(entries[k], entries, dropped))
          continue;
        dropped.push_back(entries[k].member_spelling);
        entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(k));
        changed = true;
      }
    }
    return expand(entries);
  }

private:
  consteval token_sequence expand(const std::vector<entry_spec>& entries) const {
    const token ns = t_[0];
    token_sequence members;
    token_sequence adds;
    for (const entry_spec& e : entries) {
      if (!e.usable)
        continue;
      const token use = std::meta::id(e.member_spelling);
      const token declared = e.own_member ? e.member : use;
      const token_sequence name = ^^{ \(declared) };
      const token_sequence type = e.type;
      const token_sequence value = e.value;
      if (!e.typed)
        members += ^^{ bool \(name) = false; };
      else if (e.has_default)
        members += ^^{ \(type) \(name) = \(value); };
      else
        members += ^^{ \(type) \(name){}; };
      token_sequence help = ^^{ "" };
      if (e.has_help)
        help = ^^{ \(e.help) };
      if (e.flags.empty()) {
        const token hint = std::meta::str_lit(e.hint_spelling);
        adds += ^^{ p |= lyra::arg(o.\(use), \(hint))(\(help)); };
        continue;
      }
      token_sequence names;
      for (const flag_spec& f : e.flags) {
        const token spelled = std::meta::str_lit(f.spelling);
        names += ^^{ [\(spelled)] };
      }
      if (!e.typed) {
        adds += ^^{ p |= lyra::opt(o.\(use))\(names)(\(help)); };
      } else {
        const token hint = std::meta::str_lit(e.hint_spelling);
        adds += ^^{ p |= lyra::opt(o.\(use), \(hint))\(names)(\(help)); };
      }
    }
    return ^^{
      namespace \(ns) {
        struct options {
          \(members)
        };
        inline lyra::cli make_parser([[maybe_unused]] options& o) {
          lyra::cli p;
          \(adds)
          return p;
        }
        inline options parse(int argc, const char* const* argv) {
          options o;
          auto result = make_parser(o).parse(lyra::args(argc, argv));
          if (!result)
            throw std::runtime_error(result.message());
          return o;
        }
        inline std::string help() {
          options o;
          std::ostringstream os;
          os << make_parser(o);
          return os.str();
        }
      }
    };
  }

  // Does the type or the default of e name, as a name of its own (not a member,
  // after '.', '::' or '->'), one of `left_out` that no entry of `entries`
  // declares?
  consteval bool names_left_out(const entry_spec& e, const std::vector<entry_spec>& entries,
                                const std::vector<std::string>& left_out) const {
    auto names = [&](std::size_t first, std::size_t last) {
      for (std::size_t k = first; k < last; ++k) {
        const std::string_view before = k > first ? std::string_view(sp_[k - 1]) : std::string_view();
        if (before == "." || before == "::" || before == "->")
          continue;
        const std::string_view name = sp_[k];
        bool gone = false;
        for (const std::string& d : left_out)
          gone = gone || d == name;
        for (const entry_spec& o : entries)
          gone = gone && o.member_spelling != name;
        if (gone)
          return true;
      }
      return false;
    };
    return names(e.type_first, e.type_end) || names(e.value_first, e.value_end);
  }

  // Names the member of an entry with flags for its first long flag; false
  // when it has none.
  static consteval bool name_member(entry_spec& e) {
    for (const flag_spec& f : e.flags) {
      if (!f.is_long)
        continue;
      e.member_spelling = f.spelling.substr(2);
      for (char& c : e.member_spelling)
        if (c == '-')
          c = '_';
      e.own_member = f.single_word;
      e.member = f.word;
      return true;
    }
    return false;
  }

  consteval bool opens(std::size_t i) const { return ch_[i] == '{' || ch_[i] == '(' || ch_[i] == '['; }
  consteval bool closes(std::size_t i) const { return ch_[i] == '}' || ch_[i] == ')' || ch_[i] == ']'; }
  consteval bool is_string(std::size_t i) const {
    return kd_[i] == std::meta::token_kind::literal && sp_[i][0] == '"';
  }
  consteval bool is_name(std::size_t i) const {
    return kd_[i] == std::meta::token_kind::identifier || kd_[i] == std::meta::token_kind::keyword;
  }

  // Nothing is reported while completing: the input is not finished.
  consteval void error(token at, std::string_view message, mx::__diagnostic_fixit fix = {}) {
    failed_ = true;
    if (!completing_)
      (void)mx::__error(at, message, fix);
  }
  consteval void note(token at, std::string_view message) const {
    if (!completing_)
      (void)mx::__note(at, message);
  }

  // The tokens [begin, end) are one entry, ended by the token `semi`. A
  // malformed entry is left out; the member it would declare (named for its
  // first long flag, or its positional name) is recorded, for the recovery.
  consteval void read_entry(std::size_t begin, std::size_t end, std::size_t semi) {
    entry_spec e;
    if (parse_entry(e, begin, end, semi)) {
      e.usable = !dup_;
      dup_ = false;
      entries_.push_back(std::move(e));
    } else if (name_member(e)) {
      dropped_.push_back(e.member_spelling);
    } else if (e.flags.empty() && e.typed) {
      dropped_.push_back(e.hint_spelling);
    }
  }

  // Reads the entry [begin, end) into e; false when it is malformed.
  consteval bool parse_entry(entry_spec& e, std::size_t begin, std::size_t end, std::size_t semi) {
    if (begin == end) {
      error(t_[semi], "expected an option");
      return false;
    }
    std::size_t i = begin;
    // The flags.
    while (i < end && (ch_[i] == '-' || ch_[i] == dashes)) {
      const bool is_long = ch_[i] == dashes;
      const std::string dash = is_long ? "--" : "-";
      if (i + 1 >= end || !is_name(i + 1) || !macro_kit::touching(t_[i], t_[i + 1])) {
        error(t_[i], "expected a flag name after '" + dash + "'");
        return false;
      }
      flag_spec f;
      f.first = t_[i];
      f.word = t_[i + 1];
      f.is_long = is_long;
      std::string name;
      std::size_t next = i + 2;
      if (is_long) {
        next = macro_kit::read_dashed_name(ts_, i + 1, name);
      } else {
        name = std::string(sp_[i + 1]);
      }
      f.last = t_[next - 1];
      f.single_word = next == i + 2;
      f.spelling = dash + name;
      if (auto seen = declared_.find(f.spelling); seen != declared_.end()) {
        error(f.word, "duplicate flag '" + f.spelling + "'");
        note(seen->second, "first used here");
        dup_ = true;
        f.duplicate = true;
      } else {
        declared_.emplace(f.spelling, f.word);
      }
      (void)mx::__role(f.first, f.last, mx::__semantic_token_kind::field, 0);
      e.flags.push_back(std::move(f));
      i = next;
    }

    // The value: <NAME: type>.
    std::size_t type_end = i; // the first token after the closing '>'
    bool equals_joined = false;
    if (i < end && ch_[i] == '<') {
      const std::size_t lt = i;
      ++i;
      if (i >= end || !is_name(i)) {
        error(t_[lt], "expected a name after '<'");
        return false;
      }
      e.typed = true;
      e.hint = t_[i];
      e.hint_spelling = std::string(sp_[i]);
      ++i;
      if (i >= end || ch_[i] != ':') {
        error(e.hint, "expected ':' after the name", mx::__insert_after(e.hint, ":"));
        return false;
      }
      ++i;
      // The type runs to the '>' that closes the '<': a nested '<' opens a
      // template argument list, and a joined '>>', '>=' or '>>=' is that many
      // closers (with an '=' after them for the last two).
      const std::size_t type_begin = i;
      std::size_t depth = 1;
      int nested = 0; // brackets and parentheses of the type itself
      std::size_t close = end;
      std::size_t extra = 0; // '>' of the closing token that belong to the type
      for (; i < end; ++i) {
        if (opens(i)) {
          ++nested;
        } else if (closes(i)) {
          --nested;
        } else if (nested == 0 && ch_[i] == '<') {
          ++depth;
        } else if (nested == 0 && gt_[i] != 0) {
          const std::size_t n = gt_[i];
          if (n < depth) {
            depth -= n;
          } else if (n == depth) {
            close = i;
            extra = n - 1;
            equals_joined = gteq_[i];
            break;
          } else {
            error(t_[i], "unbalanced '>' in the type");
            return false;
          }
        }
      }
      const bool closed = close < end;
      if (!closed) {
        // No '>': the type runs to the end of the entry, less a last string
        // literal, which is then the help string.
        if (end - 1 > type_begin && is_string(end - 1))
          close = end - 1;
        error(t_[close - 1], "expected '>' to close the type", mx::__insert_after(t_[close - 1], ">"));
        if (!completing_)
          return false;
      }
      e.type = ts_.subseq(type_begin, close - type_begin);
      e.type_first = type_begin;
      e.type_end = close;
      for (std::size_t k = 0; k < extra; ++k)
        e.type += std::meta::tokenize(">");
      if (e.type.empty()) {
        error(closed ? t_[close] : t_[lt], "expected a type after ':'");
        if (!completing_)
          return false;
      }
      type_end = closed ? close + 1 : close;
      i = type_end;
    }

    // The default and the help string.
    std::size_t value_begin = end;
    if (e.typed && equals_joined) {
      value_begin = type_end;
    } else if (i < end && ch_[i] == '=') {
      if (!e.typed) {
        error(t_[i], "a switch has no value to give a default");
        return false;
      }
      value_begin = i + 1;
    }
    std::size_t help_at = end; // the help string's token, or end
    if (value_begin != end || (e.typed && equals_joined)) {
      // Everything up to a last string literal (after at least one token of
      // the value) is the default.
      const token eq = equals_joined ? t_[type_end - 1] : t_[value_begin - 1];
      if (value_begin >= end) {
        error(eq, "expected a value after '='");
        return false;
      }
      std::size_t value_end = end;
      if (end - value_begin >= 2 && is_string(end - 1)) {
        help_at = end - 1;
        value_end = end - 1;
      }
      e.has_default = true;
      e.value = ts_.subseq(value_begin, value_end - value_begin);
      e.value_first = value_begin;
      e.value_end = value_end;
    } else if (i < end) {
      if (is_string(i) && i + 1 == end) {
        help_at = i;
      } else {
        if (is_string(i))
          error(t_[i + 1], "unexpected tokens after the help string");
        else
          error(t_[i], "expected a help string");
        return false;
      }
    }
    if (help_at < end) {
      e.has_help = true;
      e.help = t_[help_at];
    } else {
      error(t_[semi], "expected a help string", mx::__insert_after(t_[end - 1], " \"\""));
    }

    // The member.
    if (e.flags.empty()) {
      if (!e.typed) {
        error(t_[begin], "expected a flag or '<name: type>'");
        return false;
      }
      e.member = e.hint;
      e.member_spelling = e.hint_spelling;
      e.own_member = true;
    } else if (!name_member(e)) {
      error(e.flags[0].word, "flag '" + e.flags[0].spelling + "' needs a long name to name its member");
      return false;
    }
    return true;
  }

  token_sequence ts_;
  std::span<const token> t_;
  std::size_t n_;
  bool completing_;
  static constexpr char dashes = 1; // ch_ of '--'
  const char** sp_ = nullptr; // the spelling of each token
  char* ch_ = nullptr;        // its character when it has one, `dashes` for '--', else 0
  std::meta::token_kind* kd_ = nullptr;
  unsigned char* gt_ = nullptr; // the '>' a token closes (>, >>, >=, >>=), else 0
  bool* gteq_ = nullptr;        // and it ends with '='.
  bool failed_ = false;
  bool named_ = false;
  bool dup_ = false;
  std::vector<entry_spec> entries_;
  std::vector<std::string> dropped_; // the members of the malformed entries
  std::map<std::string, token> declared_; // flag spelling -> its name token
};

} // namespace args_lib

// (A default argument: without one, args!() is refused before the macro
// runs, as "no matching function".)
__macro args(std::meta::token_sequence ts = ^^{}) {
  if (ts.empty()) {
    std::constexpr_error_str("args", "args! expects a name and a braced list of options");
    return ^^{};
  }
  namespace mx = std::meta::__x;
  args_lib::parser p(ts);
  p.read();
  if (p.failed() && !p.completing()) {
    // What the macro defines is recovered from the entries it could read, so
    // the code after the invocation sees it.
    if (p.named())
      (void)mx::__recover(p.recovery());
    return ^^{};
  }
  return p.expansion();
}

#endif // ARGS_H
