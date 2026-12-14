// qty!: a physical quantity written as in a physics text book.
//
//   qty!(9.81 m/s^2)        // units::quantity<units::dim<1, 0, -2>>{9.81}
//   qty!(3 km + 200 m)      // units::quantity<units::dim<1, 0, 0>>{3200.0}
//   qty!(2 kg * 3 m/s^2)    // units::quantity<units::dim<1, 1, -2>>{6.0}
//   qty!(3)                 // a number alone is dimensionless
//
// The macro parses the tokens, finds each unit by reflection over the unit
// objects of namespace units, adds the dimensions, computes the value in SI
// units, and expands to a units::quantity of that value. Terms are joined by
// '+' and '-' and must have one dimension. A term is a number followed by
// units: each unit has an optional '^' integer exponent, and units are
// joined by '*', '/' or just written next to each other; '/' divides by the
// next unit only, so km/h/s is (km/h)/s. A new unit is one more
// `inline constexpr unit` in namespace units.
//
// The expansion is a do expression: one `(void)units::<unit>;` for each unit
// the user wrote (at the user's own token, so an editor can show the unit's
// documentation and go to it), then the quantity.

#ifndef QTY_H
#define QTY_H

#include <meta>
#include <__meta/token_locations.h>

#include <cstddef>
#include <limits>
#include <debugging>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "macro_kit.h"

namespace units {

// The exponents of length, mass and time of a quantity.
template <int L, int M, int T>
struct dim {};

template <class D>
struct quantity {
  double value;
};

template <class D>
constexpr quantity<D> operator+(quantity<D> a, quantity<D> b) {
  return {a.value + b.value};
}
template <class D>
constexpr quantity<D> operator-(quantity<D> a, quantity<D> b) {
  return {a.value - b.value};
}
template <int L1, int M1, int T1, int L2, int M2, int T2>
constexpr quantity<dim<L1 + L2, M1 + M2, T1 + T2>> operator*(quantity<dim<L1, M1, T1>> a,
                                                              quantity<dim<L2, M2, T2>> b) {
  return {a.value * b.value};
}
template <int L1, int M1, int T1, int L2, int M2, int T2>
constexpr quantity<dim<L1 - L2, M1 - M2, T1 - T2>> operator/(quantity<dim<L1, M1, T1>> a,
                                                              quantity<dim<L2, M2, T2>> b) {
  return {a.value / b.value};
}

// A unit of measurement: how many SI base units one of it is, and its
// dimension (exponents of length L, mass M and time T).
struct unit {
  std::string_view symbol, name, doc;
  double scale;
  int L, M, T;
};

/// The metre, the SI unit of length.
inline constexpr unit m{"m", "metre", "The metre, the SI unit of length.", 1, 1, 0, 0};
/// The kilometre: 1000 metres.
inline constexpr unit km{"km", "kilometre", "The kilometre: 1000 metres.", 1000, 1, 0, 0};
/// The centimetre: 0.01 metre.
inline constexpr unit cm{"cm", "centimetre", "The centimetre: 0.01 metre.", 0.01, 1, 0, 0};
/// The millimetre: 0.001 metre.
inline constexpr unit mm{"mm", "millimetre", "The millimetre: 0.001 metre.", 0.001, 1, 0, 0};
/// The second, the SI unit of time.
inline constexpr unit s{"s", "second", "The second, the SI unit of time.", 1, 0, 0, 1};
/// The millisecond: 0.001 second.
inline constexpr unit ms{"ms", "millisecond", "The millisecond: 0.001 second.", 0.001, 0, 0, 1};
/// The minute: 60 seconds.
inline constexpr unit min{"min", "minute", "The minute: 60 seconds.", 60, 0, 0, 1};
/// The hour: 3600 seconds.
inline constexpr unit h{"h", "hour", "The hour: 3600 seconds.", 3600, 0, 0, 1};
/// The kilogram, the SI unit of mass.
inline constexpr unit kg{"kg", "kilogram", "The kilogram, the SI unit of mass.", 1, 0, 1, 0};
/// The gram: 0.001 kilogram.
inline constexpr unit g{"g", "gram", "The gram: 0.001 kilogram.", 0.001, 0, 1, 0};
/// The newton, the SI unit of force: kg m / s^2.
inline constexpr unit N{"N", "newton", "The newton, the SI unit of force: kg m / s^2.", 1, 1, 1, -2};
/// The hertz, the SI unit of frequency: 1 / s.
inline constexpr unit Hz{"Hz", "hertz", "The hertz, the SI unit of frequency: 1 / s.", 1, 0, 0, -1};

namespace detail {

namespace mx = std::meta::__x;
using std::meta::token;

// The exponents of a dimension.
struct dims {
  int L = 0, M = 0, T = 0;
  constexpr bool operator==(const dims&) const = default;
};

// A unit of namespace units, copied out for the parse.
struct entry {
  unit u;
  dims d;
};

// Every `const unit` variable of namespace units, found by reflection.
consteval std::vector<entry> unit_table() {
  std::vector<entry> table;
  for (std::meta::info member : members_of(^^::units, std::meta::access_context::unchecked()))
    if (is_variable(member) && type_of(member) == ^^const unit) {
      unit u = std::meta::extract<unit>(member);
      table.push_back({u, {u.L, u.M, u.T}});
    }
  return table;
}

// How a dimension is called in a message: length, velocity, ..., else
// "L^2 M T^-1" with the zero terms left out.
consteval std::string dimension_name(dims d) {
  struct named {
    dims d;
    const char* name;
  };
  static constexpr named names[] = {
      {{1, 0, 0}, "length"},      {{0, 1, 0}, "mass"},     {{0, 0, 1}, "time"},
      {{1, 0, -1}, "velocity"},   {{1, 0, -2}, "acceleration"}, {{1, 1, -2}, "force"},
      {{0, 0, -1}, "frequency"},  {{2, 0, 0}, "area"},     {{3, 0, 0}, "volume"},
      {{0, 0, 0}, "dimensionless"},
  };
  for (const named& n : names)
    if (n.d == d)
      return n.name;
  std::string out;
  auto add_term = [&](char letter, int exponent) {
    if (exponent == 0)
      return;
    if (!out.empty())
      out += ' ';
    out += letter;
    if (exponent != 1)
      out += '^' + std::to_string(exponent);
  };
  add_term('L', d.L);
  add_term('M', d.M);
  add_term('T', d.T);
  return out;
}

// The unit a mistyped symbol most likely meant: a near symbol, else the unit
// whose full name has the typed letters in order ('mtr' is a metre).
consteval std::string_view suggest(std::string_view typed, const std::vector<entry>& table) {
  std::vector<std::string_view> symbols;
  for (const entry& e : table)
    symbols.push_back(e.u.symbol);
  if (std::string_view near = macro_kit::closest(typed, symbols); !near.empty())
    return near;
  std::string_view best;
  std::size_t best_length = 0;
  for (const entry& e : table) {
    std::size_t at = 0;
    for (char c : e.u.name)
      if (at < typed.size() && c == typed[at])
        ++at;
    if (typed.size() >= 2 && at == typed.size() && (best.empty() || e.u.name.size() < best_length)) {
      best = e.u.symbol;
      best_length = e.u.name.size();
    }
  }
  return best;
}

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

// value * base^exponent, by repeated squaring (a negative exponent divides);
// nullopt when the result is out of range.
consteval std::optional<double> scaled(double value, double base, int exponent) {
  double power = 1;
  for (int e = exponent < 0 ? -exponent : exponent; e != 0; e >>= 1) {
    if (e & 1) {
      auto p = checked_mul(power, base);
      if (!p)
        return std::nullopt;
      power = *p;
    }
    if (e > 1) {
      auto b = checked_mul(base, base);
      if (!b)
        return std::nullopt;
      base = *b;
    }
  }
  return exponent < 0 ? checked_div(value, power) : checked_mul(value, power);
}

// The parsed quantity: its value in SI units and its dimension.
struct quantity_value {
  double value = 0;
  dims d;
};

// One term: a number and its units, as the tokens [first, last].
struct term {
  quantity_value q;
  std::size_t first = 0, last = 0;
};

// The parse of an invocation. Each function reports its own error (at the
// token at fault) and returns false; a unit that is not known is reported
// and the parse goes on, so every unknown unit is reported at once.
class parser {
public:
  consteval parser(std::meta::token_sequence ts)
      : t_(ts.begin(), ts.size()), n_(ts.size()), table_(unit_table()) {
    for (std::size_t i = 0; i < n_; ++i)
      sp_.push_back(std::meta::stringize(t_[i]));
  }

  // The whole quantity: terms joined by '+' and '-'. False after an error.
  consteval bool parse() {
    term sum;
    if (!parse_term(0, sum))
      return false;
    std::size_t i = sum.last + 1;
    while (i < n_) {
      const std::size_t op = i;
      const bool add = sp_[op] == "+";
      role(op, mx::__semantic_token_kind::operator_);
      if (op + 1 == n_)
        return fail(op, std::string("expected a quantity after '") + std::string(sp_[op]) + "'");
      term next;
      if (!parse_term(op + 1, next))
        return false;
      if (!unit_failed_ && sum.q.d != next.q.d)
        return mismatch(op, add, sum, next);
      std::optional<double> total = checked_add(sum.q.value, add ? next.q.value : -next.q.value);
      if (!total)
        return fail(op, "quantity is out of range");
      sum.q.value = *total;
      sum.last = next.last;
      i = next.last + 1;
    }
    result_ = sum.q;
    return !unit_failed_;
  }

  consteval const quantity_value& result() const { return result_; }
  consteval const std::vector<token>& unit_tokens() const { return anchors_; }
  consteval const std::vector<entry>& table() const { return table_; }

private:
  std::span<const token> t_;
  std::size_t n_;
  std::vector<entry> table_;
  std::vector<std::string_view> sp_;
  std::vector<token> anchors_; // one per unit the user wrote
  quantity_value result_;
  bool unit_failed_ = false; // some unit was not known (already reported)

  consteval bool fail(std::size_t at, std::string message, mx::__diagnostic_fixit fix = {}) {
    (void)mx::__error(t_[at], message, fix);
    return false;
  }

  consteval void role(std::size_t at, mx::__semantic_token_kind kind) {
    (void)mx::__role(t_[at], kind);
  }

  consteval bool is_additive(std::size_t i) const { return sp_[i] == "+" || sp_[i] == "-"; }

  consteval const entry* find(std::string_view symbol) const {
    for (const entry& e : table_)
      if (e.u.symbol == symbol)
        return &e;
    return nullptr;
  }

  // The tokens first..last as written: a space where the user left one.
  consteval std::string text(std::size_t first, std::size_t last) const {
    std::string out(sp_[first]);
    for (std::size_t i = first + 1; i <= last; ++i) {
      if (!macro_kit::touching(t_[i - 1], t_[i]))
        out += ' ';
      out += sp_[i];
    }
    return out;
  }

  // 'a + b' of two dimensions: the error on the operator, a note over each
  // side.
  consteval bool mismatch(std::size_t op, bool add, const term& left, const term& right) {
    const std::string l = dimension_name(left.q.d);
    const std::string r = dimension_name(right.q.d);
    (void)mx::__error(t_[op], add ? "cannot add " + l + " and " + r
                                  : "cannot subtract " + r + " from " + l);
    (void)mx::__note(t_[left.first], t_[left.last], "'" + text(left.first, left.last) + "' is " + l);
    (void)mx::__note(t_[right.first], t_[right.last], "'" + text(right.first, right.last) + "' is " + r);
    return false;
  }

  // A number, then units, from token i; stops before a '+' or '-'.
  consteval bool parse_term(std::size_t i, term& out) {
    out.first = i;
    std::optional<double> number = macro_kit::number_value(t_[i]);
    if (!number) {
      if (macro_kit::is_name(t_[i]) && find(sp_[i]))
        return fail(i, "expected a number before unit '" + std::string(sp_[i]) + "'");
      return fail(i, "expected a number");
    }
    role(i, mx::__semantic_token_kind::number);
    if (magnitude(*number) > std::numeric_limits<double>::max())
      return fail(i, "quantity is out of range");
    out.q = {*number, {}};
    if (!parse_units(i + 1, out))
      return false;
    return true;
  }

  // unit (^ integer)? joined by '*', '/' or nothing, from token i.
  consteval bool parse_units(std::size_t i, term& out) {
    int sign = 1;           // -1 for the unit after a '/'
    bool need_unit = false; // an operator is waiting for its unit
    bool seen_unit = false;
    out.last = i - 1;
    for (; i < n_ && !is_additive(i); ++i) {
      if (sp_[i] == "*" || sp_[i] == "/") {
        if (!seen_unit || need_unit)
          return fail(i, "expected a unit");
        role(i, mx::__semantic_token_kind::operator_);
        sign = sp_[i] == "/" ? -1 : 1;
        need_unit = true;
        out.last = i;
        continue;
      }
      if (!macro_kit::is_name(t_[i]))
        return fail(i, "expected a unit");
      const entry* e = find(sp_[i]);
      if (e) {
        role(i, mx::__semantic_token_kind::type);
        anchors_.push_back(t_[i]);
      } else {
        unit_failed_ = true;
        std::string message = "unknown unit '" + std::string(sp_[i]) + "'";
        std::string_view near = suggest(sp_[i], table_);
        if (near.empty())
          (void)mx::__error(t_[i], message);
        else
          (void)mx::__error(t_[i], message + "; did you mean '" + std::string(near) + "'?",
                            mx::__replace(t_[i], t_[i], near));
      }
      int exponent = 1;
      if (i + 1 < n_ && sp_[i + 1] == "^") {
        role(i + 1, mx::__semantic_token_kind::operator_);
        if (!parse_exponent(i + 2, exponent, i))
          return false;
      }
      if (e) {
        std::optional<double> value = scaled(out.q.value, e->u.scale, sign * exponent);
        if (!value)
          return fail(out.first, "quantity is out of range");
        out.q.value = *value;
        out.q.d.L += sign * exponent * e->d.L;
        out.q.d.M += sign * exponent * e->d.M;
        out.q.d.T += sign * exponent * e->d.T;
      }
      sign = 1;
      need_unit = false;
      seen_unit = true;
      out.last = i;
    }
    if (need_unit)
      return fail(out.last, "expected a unit after '" + std::string(sp_[out.last]) + "'");
    return true;
  }

  // An optionally negative integer at token i (after the '^' at i - 1).
  // `at` is the caller's token index, left on the integer.
  consteval bool parse_exponent(std::size_t i, int& exponent, std::size_t& at) {
    bool negative = false;
    if (i < n_ && sp_[i] == "-") {
      role(i, mx::__semantic_token_kind::operator_);
      negative = true;
      ++i;
    }
    if (i >= n_)
      return fail(i - 1, "exponent must be an integer");
    std::optional<long long> value = macro_kit::integer_value(t_[i]);
    if (!value)
      return fail(i, "exponent must be an integer");
    if (*value > 1000)
      return fail(i, "exponent is out of range");
    exponent = negative ? -static_cast<int>(*value) : static_cast<int>(*value);
    at = i; // the caller's loop increment then moves past the integer
    return true;
  }
};

} // namespace detail
} // namespace units

// (A default argument: without one, qty!() is refused before the macro runs,
// as "no matching function".)
__macro qty(std::meta::token_sequence ts = ^^{}) {
  namespace mx = std::meta::__x;
  using std::meta::token;
  using std::meta::token_sequence;

  if (ts.empty()) {
    std::constexpr_error_str("qty", "qty! expects a quantity, such as 3 km");
    return ^^{};
  }
  units::detail::parser parse(ts);
  // At the cursor: every unit is a candidate (the editor filters by what is
  // typed), and nothing is reported.
  if (macro_kit::completing(ts)) {
    for (token t : ts)
      if (mx::__is_completion(t))
        for (const units::detail::entry& e : parse.table())
          (void)mx::__complete(t, e.u.symbol, e.u.symbol, mx::__completion_kind::value,
                               e.u.name, e.u.doc);
    return ^^{ 0 };
  }
  if (!parse.parse())
    return ^^{ 0 };

  token_sequence anchors; // (void)units::km; ... one for each unit written
  for (token t : parse.unit_tokens())
    anchors += ^^{ (void)::units::\(t); };
  const units::detail::dims d = parse.result().d;
  const std::meta::info value = std::meta::reflect_constant(parse.result().value);
  return ^^{ do {
    \(anchors)
    do_return ::units::quantity<::units::dim<\(std::meta::tokenize(d.L)), \(std::meta::tokenize(d.M)), \(std::meta::tokenize(d.T))>>{\(value)};
  } };
}

#endif // QTY_H
