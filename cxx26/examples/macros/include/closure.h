// closure!: Rust-style closures, `closure!(|x| x > 1)`.
//
//   closure!(|a, b| a + b)                   [&](auto&& a, auto&& b) { return a + b; }
//   closure!(|| 42)                          [&]() { return 42; }
//   closure!(|x: int, y: int| x * y)         [&](int x, int y) { return x * y; }
//   closure!(|const std::string& s| s.size())  C++ parameter declarations are kept
//   closure!(|_| 7)                          an unused parameter
//   closure!(|x| -> double { return x / 2.0; })  a return type needs a block body, as in Rust
//   closure!(|x| { total += x; return total; })  a block body is kept as written
//   closure!(move |x| { n += x; return n; })     [=](auto&& x) mutable { ... }
//   closure!([q = std::move(p)] |x| *q + x)      an explicit capture list, as written
//
// Captures are by reference unless `move` (which copies, like [=], not a real
// move) or a capture list is written. A parameter without a type is
// `auto&&`; `name: Type` is Rust's order.
//
// Where the closure is written is asked with std::meta::current_function(),
// which in a macro body describes the invocation point (it throws outside a
// function). A lambda at namespace scope (a global, a static data member, a
// default argument, a template argument) cannot have a capture-default, so
// there `closure!(|x| x > 1)` has no captures, `[]`, and `move` is `[]` and
// `mutable`; in a function body the defaults are `[&]` and `[=]`.
//
// Limits:
// - A typed parameter whose type has a top-level comma
//   (`m: std::map<int, int>`) is split at it, because '<' is not tracked (it can
//   be less-than); name the type with an alias.
#ifndef CLOSURE_H
#define CLOSURE_H

#include <meta>

#include <cstddef>
#include <debugging>
#include <span>
#include <string>
#include <vector>

#include "macro_kit.h"

namespace closure_lib {

namespace mx = std::meta::__x;
using std::meta::token;
using std::meta::token_kind;
using std::meta::token_sequence;
using std::meta::punctuator;

class parser {
public:
  // \p local: the closure is written in a function body, where a lambda may
  // have a capture-default.
  consteval parser(token_sequence ts, bool local)
      : t_(ts.begin(), ts.end()), completing_(macro_kit::completing(ts)), local_(local) {}

  consteval bool failed() const { return failed_; }

  // The lambda for the tokens, or an empty sequence when failed().
  consteval token_sequence run() {
    if (t_.empty()) {
      failed_ = true;
      if (!completing_)
        std::constexpr_error_str("closure", "closure! expects '|' or '||'");
      return token_sequence();
    }
    token_sequence captures = local_ ? ^^{ & } : ^^{};
    token_sequence specifiers = ^^{};
    if (!read_captures(captures, specifiers))
      return token_sequence();
    token_sequence params = ^^{};
    if (!read_parameters(params))
      return token_sequence();
    token_sequence result = ^^{};
    if (!read_return_type(result))
      return token_sequence();
    if (i_ == t_.size()) {
      error(t_.back(), "a closure needs a body");
      return token_sequence();
    }

    token_sequence body;
    for (std::size_t j = i_; j != t_.size(); ++j)
      body += t_[j];
    // A block is the body as written; anything else is the returned expression.
    if (is(t_[i_], punctuator::left_brace))
      return ^^{ [\(captures)](\(params)) \(specifiers) \(result) \(body) };
    return ^^{ [\(captures)](\(params)) \(specifiers) \(result) { return \(body); } };
  }

private:
  std::vector<token> t_;
  std::size_t i_ = 0;
  bool completing_;
  bool local_;
  bool failed_ = false;

  // While the editor is completing, an unfinished closure is not an error.
  consteval void error(token at, const char *message) {
    failed_ = true;
    if (!completing_)
      (void)mx::__error(at, message);
  }

  consteval void error(token first, token last, const char *message) {
    failed_ = true;
    if (!completing_)
      (void)mx::__error(first, last, message);
  }

  static consteval bool is(token tok, punctuator pun) {
    return std::meta::token_kind_of(tok) == token_kind::punctuator &&
           std::meta::punctuator_of(tok) == pun;
  }
  static consteval bool opens(token tok) {
    return is(tok, punctuator::left_paren) || is(tok, punctuator::left_square) ||
           is(tok, punctuator::left_brace);
  }
  static consteval bool closes(token tok) {
    return is(tok, punctuator::right_paren) || is(tok, punctuator::right_square) ||
           is(tok, punctuator::right_brace);
  }

  // `[...]` is taken as written; `move` is `[=]` and `mutable`; the default is `[&]`
  // (outside a function there is no capture-default: `[]`).
  consteval bool read_captures(token_sequence &captures, token_sequence &specifiers) {
    if (is(t_[i_], punctuator::left_square)) {
      std::size_t depth = 0;
      std::size_t end = i_;
      for (; end != t_.size(); ++end) {
        if (opens(t_[end]))
          ++depth;
        else if (closes(t_[end]) && --depth == 0)
          break;
      }
      if (end == t_.size()) {
        error(t_[i_], t_.back(), "the capture list is not closed by ']'");
        return false;
      }
      captures = token_sequence();
      for (std::size_t j = i_ + 1; j != end; ++j)
        captures += t_[j];
      i_ = end + 1;
    } else if (t_[i_] == std::meta::id("move")) {
      captures = local_ ? ^^{ = } : ^^{};
      specifiers = ^^{ mutable };
      ++i_;
    }
    return true;
  }

  // `||`, or `|a, b|`.
  consteval bool read_parameters(token_sequence &params) {
    if (i_ == t_.size()) {
      error(t_.back(), "expected '|' or '||' after the captures");
      return false;
    }
    if (is(t_[i_], punctuator::pipe_pipe)) {
      ++i_;
      return true;
    }
    if (!is(t_[i_], punctuator::pipe)) {
      error(t_[i_], "a closure starts with '|' or '||'");
      return false;
    }
    const token open = t_[i_++];
    std::size_t depth = 0;
    std::size_t begin = i_;
    bool first = true;
    for (; i_ != t_.size(); ++i_) {
      const bool last = depth == 0 && is(t_[i_], punctuator::pipe);
      if (last || (depth == 0 && is(t_[i_], punctuator::comma))) {
        // `||` is not a thing here: `|x, |` and `| |` are an empty list only when nothing came before.
        if (i_ != begin || !last || !first) {
          if (!first)
            params += ^^{ , };
          if (!parameter(begin, i_, params))
            return false;
          first = false;
        }
        begin = i_ + 1;
        if (last) {
          ++i_;
          return true;
        }
      } else if (opens(t_[i_])) {
        ++depth;
      } else if (closes(t_[i_])) {
        --depth;
      }
    }
    error(open, t_.back(), "the parameter list is not closed by '|'");
    return false;
  }

  // One parameter in [begin, end): `x`, `_`, `x: Type` or a C++ declaration.
  consteval bool parameter(std::size_t begin, std::size_t end, token_sequence &params) {
    if (begin == end) {
      error(t_[begin - 1], "empty parameter");
      return false;
    }
    std::size_t depth = 0;
    for (std::size_t k = begin; k != end; ++k) {
      if (opens(t_[k]))
        ++depth;
      else if (closes(t_[k]))
        --depth;
      else if (depth == 0 && is(t_[k], punctuator::colon)) {
        if (k != begin + 1 || std::meta::token_kind_of(t_[begin]) != token_kind::identifier) {
          error(t_[begin], t_[k], "a typed parameter is `name: Type`");
          return false;
        }
        if (k + 1 == end) {
          error(t_[k], "a type must follow ':'");
          return false;
        }
        token_sequence type;
        for (std::size_t j = k + 1; j != end; ++j)
          type += t_[j];
        params += ^^{ \(type) \(t_[begin]) };
        return true;
      }
    }
    if (end - begin == 1) {
      if (std::meta::token_kind_of(t_[begin]) != token_kind::identifier) {
        error(t_[begin], "a parameter is a name, `_`, `name: Type` or a C++ declaration");
        return false;
      }
      params += ^^{ auto&& \(t_[begin]) };
      return true;
    }
    for (std::size_t j = begin; j != end; ++j) // `Type x`: already a declaration
      params += t_[j];
    return true;
  }

  // `-> Type` up to the block that is the body.
  consteval bool read_return_type(token_sequence &result) {
    if (i_ == t_.size() || !is(t_[i_], punctuator::arrow))
      return true;
    const token arrow = t_[i_];
    result += t_[i_++];
    std::size_t depth = 0;
    while (i_ != t_.size() && !(depth == 0 && is(t_[i_], punctuator::left_brace))) {
      if (opens(t_[i_]))
        ++depth;
      else if (closes(t_[i_]))
        --depth;
      result += t_[i_++];
    }
    if (i_ == t_.size()) {
      error(arrow, t_.back(), "a closure with a return type has a block body");
      return false;
    }
    return true;
  }
};

// Whether the closure is written in a function body. Called from the macro
// body, std::meta::current_function() is the function around the invocation
// and throws where there is none (namespace or class scope).
consteval bool in_function() {
  try {
    (void)std::meta::current_function();
    return true;
  } catch (const std::meta::exception &) {
    return false;
  }
}

} // namespace closure_lib

__macro closure(std::meta::token_sequence ts = ^^{}) {
  closure_lib::parser parse(ts, closure_lib::in_function());
  const std::meta::token_sequence lambda = parse.run();
  if (parse.failed()) {
    // The code after the invocation keeps compiling against a lambda of any arity.
    (void)closure_lib::mx::__recover(^^{ [](auto&&...) {} });
    return ^^{ [](auto&&...) {} };
  }
  return lambda;
}

#endif // CLOSURE_H
