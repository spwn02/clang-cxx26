// sql!: a SELECT written as tokens becomes a typed query over the structs of a
// namespace, checked against their members.
//
//   namespace shop { struct users { std::string name; int age; std::string email; }; }
//
//   auto q = sql!<^^shop>(SELECT u.name, u.age FROM users AS u
//                         WHERE u.age > {min_age} AND u.name <> "root");
//   decltype(q)::row            // std::tuple<std::string, int>
//   q.run(rows)                 // std::vector<row> of the users that match
//   q.to_string()               // SELECT name, age FROM users WHERE (age > ?) AND (name <> 'root')
//
// The grammar (keywords in any case):
//
//   SELECT (* | [alias.]column, ...) FROM table [AS alias]
//     [WHERE predicate] [ORDER BY [alias.]column [ASC | DESC]]
//
//   predicate = comparison | NOT predicate | predicate AND predicate
//             | predicate OR predicate | ( predicate )         (AND binds tighter than OR)
//   comparison = operand (= <> < <= > >=) operand
//   operand    = [alias.]column | integer | floating literal | "string" | {expression}
//
// A table is a class type among the members of the namespace; a column is a
// non-static data member of it. A `{expression}` is a C++ expression
// evaluated once, when the query is built; its type is
// std::decay_t<decltype((expression))>. The macro checks a column against a
// literal (a number needs an arithmetic or enumeration column, a string a
// column convertible to std::string_view) but not against a `{expression}`:
// the C++ comparison in run does.
//
// The expansion is a do expression: a variable for the value of each
// `{expression}`, then one anchor for each table and column token
// ((void)sizeof(Schema::table); (void)&Table::column;), built with the user's
// own token so that hover, go-to-definition and rename reach the member, then
// the query, built from sql_lib::make_select with the value of each node
// (sql_lib::eq{...}, sql_lib::and_{...}) deduced from its operands. The type
// of the query does not remember `*` or an alias, so to_string prints the
// column list and no alias. Each table and column token, and a table name
// written as a qualifier, also refers to its declaration, renamed through the
// query, so that a query with an error keeps them; a type mismatch has its
// note at the column's declaration. An alias refers to the table too, not
// renamed through the query, and each use of it is linked to the alias after
// AS, so that renaming the alias renames its uses.
//
// Made tokens: the type pieces (sql_lib::..., &[:member:]) are spelled in this
// header and point there; the anchors and each literal or expression are the
// user's own tokens.

#ifndef SQL_H
#define SQL_H

#include <meta>
#include <__meta/token_locations.h>

#include <algorithm>
#include <cstddef>
#include <debugging>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

#include "macro_kit.h"

namespace sql_lib {

// ------------------------------------------------------------------ the ADT --

namespace detail {
// (Declared only, to name the parts of a pointer to member in decltype.)
template <class T, class C>
T value_of_member(T C::*);
template <class T, class C>
C class_of_member(T C::*);
} // namespace detail

// The type of the member a pointer to member designates, and its class.
template <auto M>
using member_t = decltype(detail::value_of_member(M));
template <auto M>
using class_t = decltype(detail::class_of_member(M));

// The selected columns, in order, by pointer to member.
template <auto... Ms>
struct columns {
  using row = std::tuple<member_t<Ms>...>;

  template <class Table>
  static constexpr row make(const Table& t) {
    return row{t.*Ms...};
  }
};

template <class T>
struct from {
  using table = T;
};

template <auto M>
struct col {};
template <class T>
struct param {
  T value;
};
template <class T>
struct lit {
  T value;
};

template <class L, class R>
struct eq {
  L lhs;
  R rhs;
};
template <class L, class R>
struct ne {
  L lhs;
  R rhs;
};
template <class L, class R>
struct lt {
  L lhs;
  R rhs;
};
template <class L, class R>
struct le {
  L lhs;
  R rhs;
};
template <class L, class R>
struct gt {
  L lhs;
  R rhs;
};
template <class L, class R>
struct ge {
  L lhs;
  R rhs;
};
template <class L, class R>
struct and_ {
  L lhs;
  R rhs;
};
template <class L, class R>
struct or_ {
  L lhs;
  R rhs;
};
template <class E>
struct not_ {
  E e;
};

template <class P>
struct where {
  P pred;
};
struct no_where {};

template <auto M, bool Desc>
struct order_by {};
struct no_order {};

// not_{e} would copy e when e is itself a not_ (class template argument
// deduction prefers the copy), so the macro negates through this function.
template <class E>
constexpr not_<E> negate(E e) {
  return not_<E>{std::move(e)};
}

namespace detail {

// The name of the column M designates.
template <auto M>
consteval std::string_view column_name() {
  std::string_view name;
  template for (constexpr std::meta::info member :
                std::define_static_array(std::meta::nonstatic_data_members_of(
                    ^^class_t<M>, std::meta::access_context::unchecked()))) {
    if constexpr (std::is_same_v<decltype(&[:member:]), decltype(M)>) {
      if (&[:member:] == M)
        name = std::meta::identifier_of(member);
    }
  }
  return name;
}

// ---------------------------------------------------------------- running ----

template <auto M, class Table>
constexpr const auto& operand(const col<M>&, const Table& t) {
  return t.*M;
}
template <class T, class Table>
constexpr const T& operand(const param<T>& p, const Table&) {
  return p.value;
}
template <class T, class Table>
constexpr const T& operand(const lit<T>& l, const Table&) {
  return l.value;
}

// (The connectives call each other and the comparisons: declared first.)
template <class L, class R, class Table>
constexpr bool holds(const and_<L, R>& e, const Table& t);
template <class L, class R, class Table>
constexpr bool holds(const or_<L, R>& e, const Table& t);
template <class E, class Table>
constexpr bool holds(const not_<E>& e, const Table& t);

template <class L, class R, class Table>
constexpr bool holds(const eq<L, R>& e, const Table& t) {
  return operand(e.lhs, t) == operand(e.rhs, t);
}
template <class L, class R, class Table>
constexpr bool holds(const ne<L, R>& e, const Table& t) {
  return operand(e.lhs, t) != operand(e.rhs, t);
}
template <class L, class R, class Table>
constexpr bool holds(const lt<L, R>& e, const Table& t) {
  return operand(e.lhs, t) < operand(e.rhs, t);
}
template <class L, class R, class Table>
constexpr bool holds(const le<L, R>& e, const Table& t) {
  return operand(e.lhs, t) <= operand(e.rhs, t);
}
template <class L, class R, class Table>
constexpr bool holds(const gt<L, R>& e, const Table& t) {
  return operand(e.lhs, t) > operand(e.rhs, t);
}
template <class L, class R, class Table>
constexpr bool holds(const ge<L, R>& e, const Table& t) {
  return operand(e.lhs, t) >= operand(e.rhs, t);
}
template <class L, class R, class Table>
constexpr bool holds(const and_<L, R>& e, const Table& t) {
  return holds(e.lhs, t) && holds(e.rhs, t);
}
template <class L, class R, class Table>
constexpr bool holds(const or_<L, R>& e, const Table& t) {
  return holds(e.lhs, t) || holds(e.rhs, t);
}
template <class E, class Table>
constexpr bool holds(const not_<E>& e, const Table& t) {
  return !holds(e.e, t);
}
template <class P, class Table>
constexpr bool holds(const where<P>& w, const Table& t) {
  return holds(w.pred, t);
}
template <class Table>
constexpr bool holds(const no_where&, const Table&) {
  return true;
}

// Whether the rows are put in order, and which way.
template <class Order>
struct ordering {
  static constexpr bool ordered = false;
};
template <auto M, bool Desc>
struct ordering<order_by<M, Desc>> {
  static constexpr bool ordered = true;
  template <class Table>
  static constexpr bool before(const Table* a, const Table* b) {
    return Desc ? b->*M < a->*M : a->*M < b->*M;
  }
};

// ------------------------------------------------------------- the text ----

// Where an expression stands in a predicate: it decides the parentheses.
enum class position { top, conjunct, disjunct, negated };

inline void write_literal(std::string& out, std::string_view text) {
  out += '\'';
  for (char c : text) {
    if (c == '\'')
      out += '\'';
    out += c;
  }
  out += '\'';
}

template <class T>
void write_literal(std::string& out, const T& value) {
  if constexpr (std::is_convertible_v<const T&, std::string_view>) {
    write_literal(out, std::string_view(value));
  } else if constexpr (std::is_floating_point_v<T>) {
    std::string text = std::format("{}", value);
    if (text.find_first_of(".eEna") == std::string::npos)
      text += ".0"; // 12 is written 12.0, as it was a floating literal
    out += text;
  } else {
    out += std::format("{}", value);
  }
}

template <auto M>
void write_operand(std::string& out, const col<M>&) {
  out += column_name<M>();
}
template <class T>
void write_operand(std::string& out, const param<T>&) {
  out += '?';
}
template <class T>
void write_operand(std::string& out, const lit<T>& l) {
  write_literal(out, l.value);
}

template <class L, class R>
void write_comparison(std::string& out, std::string_view op, const L& lhs, const R& rhs, position p) {
  if (p != position::top)
    out += '(';
  write_operand(out, lhs);
  out += ' ';
  out += op;
  out += ' ';
  write_operand(out, rhs);
  if (p != position::top)
    out += ')';
}

template <class L, class R>
void write_predicate(std::string& out, const and_<L, R>& e, position p);
template <class L, class R>
void write_predicate(std::string& out, const or_<L, R>& e, position p);
template <class E>
void write_predicate(std::string& out, const not_<E>& e, position p);

template <class L, class R>
void write_predicate(std::string& out, const eq<L, R>& e, position p) {
  write_comparison(out, "=", e.lhs, e.rhs, p);
}
template <class L, class R>
void write_predicate(std::string& out, const ne<L, R>& e, position p) {
  write_comparison(out, "<>", e.lhs, e.rhs, p);
}
template <class L, class R>
void write_predicate(std::string& out, const lt<L, R>& e, position p) {
  write_comparison(out, "<", e.lhs, e.rhs, p);
}
template <class L, class R>
void write_predicate(std::string& out, const le<L, R>& e, position p) {
  write_comparison(out, "<=", e.lhs, e.rhs, p);
}
template <class L, class R>
void write_predicate(std::string& out, const gt<L, R>& e, position p) {
  write_comparison(out, ">", e.lhs, e.rhs, p);
}
template <class L, class R>
void write_predicate(std::string& out, const ge<L, R>& e, position p) {
  write_comparison(out, ">=", e.lhs, e.rhs, p);
}
template <class L, class R>
void write_predicate(std::string& out, const and_<L, R>& e, position p) {
  const bool wrap = p == position::disjunct || p == position::negated;
  if (wrap)
    out += '(';
  write_predicate(out, e.lhs, position::conjunct);
  out += " AND ";
  write_predicate(out, e.rhs, position::conjunct);
  if (wrap)
    out += ')';
}
template <class L, class R>
void write_predicate(std::string& out, const or_<L, R>& e, position p) {
  const bool wrap = p == position::conjunct || p == position::negated;
  if (wrap)
    out += '(';
  write_predicate(out, e.lhs, position::disjunct);
  out += " OR ";
  write_predicate(out, e.rhs, position::disjunct);
  if (wrap)
    out += ')';
}
template <class E>
void write_predicate(std::string& out, const not_<E>& e, position) {
  out += "NOT ";
  write_predicate(out, e.e, position::negated);
}

inline void write_where(std::string&, const no_where&) {}
template <class P>
void write_where(std::string& out, const where<P>& w) {
  out += " WHERE ";
  write_predicate(out, w.pred, position::top);
}

template <auto... Ms>
void write_columns(std::string& out, columns<Ms...>) {
  const char* separator = "";
  ((out += separator, out += column_name<Ms>(), separator = ", "), ...);
}

inline void write_order(std::string&, no_order) {}
template <auto M, bool Desc>
void write_order(std::string& out, order_by<M, Desc>) {
  out += " ORDER BY ";
  out += column_name<M>();
  out += Desc ? " DESC" : " ASC";
}

} // namespace detail

// A query: the selected columns of one table, the rows that satisfy the
// predicate, in the order asked for.
template <class Cols, class From, class Where, class Order>
struct select {
  using table = typename From::table;
  using row = typename Cols::row;

  Where where;

  // The selected columns of each row of `rows` that satisfies the predicate,
  // ordered by the ORDER BY column (rows with equal keys keep their order).
  constexpr std::vector<row> run(std::span<const table> rows) const {
    std::vector<const table*> chosen;
    for (const table& r : rows)
      if (detail::holds(where, r))
        chosen.push_back(&r);
    using ordering = detail::ordering<Order>;
    if constexpr (ordering::ordered)
      std::stable_sort(chosen.begin(), chosen.end(), [](const table* a, const table* b) {
        return ordering::before(a, b);
      });
    std::vector<row> out;
    out.reserve(chosen.size());
    for (const table* r : chosen)
      out.push_back(Cols::make(*r));
    return out;
  }

  // The query as SQL text: parameters are '?', string literals single-quoted,
  // each comparison under AND or OR parenthesized. (The type does not
  // remember `*` or an alias: the columns are listed, unqualified.)
  std::string to_string() const {
    std::string out = "SELECT ";
    detail::write_columns(out, Cols{});
    out += " FROM ";
    out += std::meta::identifier_of(std::meta::dealias(^^table));
    detail::write_where(out, where);
    detail::write_order(out, Order{});
    return out;
  }
};

template <class Cols, class From, class Order, class Where>
constexpr select<Cols, From, Where, Order> make_select(Where w) {
  return select<Cols, From, Where, Order>{std::move(w)};
}

// ---------------------------------------------------------------- the parse --

namespace detail {

namespace mx = std::meta::__x;
using std::meta::token;
using std::meta::token_sequence;

constexpr std::size_t none = static_cast<std::size_t>(-1);

enum class keyword : unsigned char { none, select, from, as, where, order, by, asc, desc, and_, or_, not_ };

consteval bool equal_ignoring_case(std::string_view text, std::string_view lower) {
  if (text.size() != lower.size())
    return false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
    if (c != lower[i])
      return false;
  }
  return true;
}

// The keyword a name spells, in any case (`and`, `or` and `not` arrive as C++
// alternative tokens, but they spell the same). Only the length is looked at
// first: a large input has many tokens, and the evaluator pays for each
// comparison.
consteval keyword keyword_of(std::string_view text) {
  switch (text.size()) {
  case 2:
    if (equal_ignoring_case(text, "as"))
      return keyword::as;
    if (equal_ignoring_case(text, "or"))
      return keyword::or_;
    if (equal_ignoring_case(text, "by"))
      return keyword::by;
    break;
  case 3:
    if (equal_ignoring_case(text, "and"))
      return keyword::and_;
    if (equal_ignoring_case(text, "not"))
      return keyword::not_;
    if (equal_ignoring_case(text, "asc"))
      return keyword::asc;
    break;
  case 4:
    if (equal_ignoring_case(text, "from"))
      return keyword::from;
    if (equal_ignoring_case(text, "desc"))
      return keyword::desc;
    break;
  case 5:
    if (equal_ignoring_case(text, "where"))
      return keyword::where;
    if (equal_ignoring_case(text, "order"))
      return keyword::order;
    break;
  case 6:
    if (equal_ignoring_case(text, "select"))
      return keyword::select;
    break;
  default:
    break;
  }
  return keyword::none;
}

// How a type is shown in a message: the two common string types by their
// names, anything else as the compiler displays it.
consteval std::string type_name(std::meta::info type) {
  if (type == std::meta::dealias(^^std::string))
    return "std::string";
  if (type == std::meta::dealias(^^std::string_view))
    return "std::string_view";
  return std::string(std::meta::display_string_of(type));
}

struct column_info {
  std::meta::info member;
  std::string_view name;
  std::meta::info type;
};

// A name in the select list or an ORDER BY: `[qualifier .] name`, by token index.
struct reference {
  std::size_t qualifier = none;
  std::size_t name = none;
};

// What a comparison operand is, for the type check.
enum class operand_kind : unsigned char { column, number, string, parameter };

struct operand_info {
  operand_kind kind = operand_kind::parameter;
  token_sequence init;
  std::size_t at = none;     // the token to point at
  std::size_t column = none; // for a column: its index in the table
};

struct predicate {
  token_sequence init;
  bool ok = false;
};

// The parse of one invocation, which also writes the code it expands to. An
// error is reported at the token at fault, and the parse goes on past errors
// that leave the structure clear (a name that does not resolve, a type
// mismatch), so that every such error is reported at once; a syntax error
// ends the parse. While the editor is completing nothing is reported (an
// unfinished input is not an error), a clause that stops at the cursor counts
// as closed, and the candidates for the token at the cursor are offered.
class parser {
public:
  consteval parser(std::meta::info schema, token_sequence ts)
      : schema_(schema), ts_(ts), t_(ts.begin(), ts.size()), n_(ts.size()), cursor_(ts.size()),
        text_(ts.size()), kind_(ts.size()), keyword_(ts.size(), keyword::none), match_(ts.size(), ts.size()) {
    std::vector<std::size_t> open;
    for (std::size_t i = 0; i < n_; ++i) {
      text_[i] = std::meta::stringize(t_[i]);
      kind_[i] = std::meta::token_kind_of(t_[i]);
      if (mx::__is_completion(t_[i]))
        cursor_ = i;
      const char c = text_[i].empty() ? '\0' : text_[i][0];
      if (kind_[i] != std::meta::token_kind::literal && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
        keyword_[i] = keyword_of(text_[i]);
      if (text_[i].size() == 1) {
        if (c == '{' || c == '(' || c == '[') {
          open.push_back(i);
        } else if ((c == '}' || c == ')' || c == ']') && !open.empty()) {
          match_[open.back()] = i;
          open.pop_back();
        }
      }
    }
    where_ = ^^{ ::sql_lib::no_where{} };
    order_ = ^^{ ::sql_lib::no_order };
    for (std::meta::info m : std::meta::members_of(schema_, std::meta::access_context::unchecked()))
      if (std::meta::is_type(m) && std::meta::is_class_type(m) && std::meta::has_identifier(m))
        tables_.push_back({m, std::meta::identifier_of(m)});
  }

  consteval void parse() {
    if (!is_keyword(0, keyword::select)) {
      error(t_[0], "expected SELECT");
      return;
    }
    role(0, mx::__semantic_token_kind::keyword);
    pos_ = 1;
    std::vector<reference> selected;
    if (!select_list(selected))
      return;
    if (!from_clause())
      return;
    resolve_selected(selected);
    if (pos_ < n_ && is_keyword(pos_, keyword::where)) {
      role(pos_++, mx::__semantic_token_kind::keyword);
      const predicate p = parse_or();
      if (!p.ok)
        return;
      where_ = ^^{ ::sql_lib::where{ \(p.init) } };
      if (!after_predicate())
        return;
    }
    if (pos_ < n_ && is_keyword(pos_, keyword::order))
      if (!order_clause())
        return;
    if (pos_ < n_)
      error(t_[pos_], "unexpected '" + std::string(text_[pos_]) + "'");
  }

  consteval bool failed() const { return failed_; }
  consteval bool completing() const { return cursor_ < n_; }
  // The query names its table, so the expansion can refer to it.
  consteval bool resolved() const { return table_known_; }

  // The query: after the aliases of the parameters and one anchor for each
  // table and column token.
  consteval token_sequence expansion() const {
    const token_sequence values = values_;
    const token_sequence anchors = anchors_;
    const token_sequence columns = column_list();
    const token_sequence where_clause = where_;
    const token_sequence order = order_;
    const std::meta::info table = table_.type;
    return ^^{ do {
      \(values)
      \(anchors)
      do_return ::sql_lib::make_select<::sql_lib::columns<\(columns)>, ::sql_lib::from<typename [:\(table):]>, \(order)>(
          \(where_clause));
    } };
  }

  // What to expand to while completing and the parse did not finish: only the
  // parameters, where the user's C++ is.
  consteval token_sequence parameters_only() const {
    const token_sequence values = values_;
    return ^^{ do {
      \(values)
      do_return 0;
    } };
  }

private:
  std::meta::info schema_;
  token_sequence ts_;
  std::span<const token> t_;
  std::size_t n_;
  std::size_t cursor_; // the completion token, or n_
  std::vector<std::string_view> text_;
  std::vector<std::meta::token_kind> kind_;
  std::vector<keyword> keyword_;
  std::vector<std::size_t> match_; // for each bracket, the index of its partner
  std::size_t pos_ = 0;
  bool failed_ = false;

  struct table_entry {
    std::meta::info type;
    std::string_view name;
  };
  std::vector<table_entry> tables_;

  bool table_known_ = false;
  table_entry table_{};
  std::size_t table_at_ = none;
  std::size_t alias_at_ = none;
  std::vector<column_info> columns_;
  bool star_ = false;
  std::size_t cursor_in_select_list_ = none; // the completion token, offered once the table is known

  token_sequence values_;  // a variable for the value of each parameter
  token_sequence anchors_; // one for each table and column token
  token_sequence where_;
  token_sequence order_;
  std::vector<std::size_t> selected_members_; // indexes into columns_
  std::size_t parameter_count_ = 0;

  // ---------------------------------------------------------- diagnostics ----

  consteval void error(token at, std::string message, mx::__diagnostic_fixit fix = {}) {
    failed_ = true;
    if (!completing())
      (void)mx::__error(at, message, fix);
  }

  // A note at a declaration (a column's member).
  consteval void note(std::meta::info declaration, std::string message) {
    if (!completing())
      (void)mx::__note(declaration, message);
  }

  // The last token, where an error about something missing at the end of the
  // input is reported.
  consteval token last() const { return t_[n_ - 1]; }

  // The token to point at when something is missing at pos_.
  consteval token here() const { return pos_ < n_ ? t_[pos_] : last(); }

  consteval void role(std::size_t i, mx::__semantic_token_kind kind, unsigned modifiers = 0) {
    (void)mx::__role(t_[i], kind, modifiers);
  }

  // ------------------------------------------------------------ the tokens ----

  // The token at pos_ is the one the editor is completing at. (cursor_ is n_
  // when there is none, which is also pos_ at the end of the input.)
  consteval bool at_cursor() const { return pos_ < n_ && pos_ == cursor_; }
  consteval bool is_keyword(std::size_t i, keyword k) const { return i < n_ && keyword_[i] == k; }
  consteval bool is_punct(std::size_t i, char c) const { return i < n_ && text_[i].size() == 1 && text_[i][0] == c; }
  consteval bool is_name_at(std::size_t i) const {
    return i < n_ && i != cursor_ && (kind_[i] == std::meta::token_kind::identifier ||
                                      kind_[i] == std::meta::token_kind::keyword);
  }
  // A name that is not one of the query's own keywords.
  consteval bool is_plain_name(std::size_t i) const { return is_name_at(i) && keyword_[i] == keyword::none; }

  // ------------------------------------------------------------ completion ----

  consteval void offer_columns() const {
    if (!table_known_)
      return;
    for (const column_info& c : columns_)
      (void)mx::__complete(t_[cursor_], c.name, c.name, mx::__completion_kind::field,
                           type_name(c.type), "A column of " + std::string(table_.name));
  }

  consteval void offer_tables() const {
    for (const table_entry& t : tables_)
      (void)mx::__complete(t_[cursor_], t.name, t.name, mx::__completion_kind::class_, "table");
  }

  consteval void offer_keywords(std::initializer_list<std::string_view> words) const {
    for (std::string_view w : words)
      (void)mx::__complete(t_[cursor_], w, w, mx::__completion_kind::keyword, "keyword");
  }

  // ----------------------------------------------------------- the clauses ----

  // `*` or the references of the select list, up to FROM. Returns false when
  // the parse cannot go on.
  consteval bool select_list(std::vector<reference>& selected) {
    if (is_punct(pos_, '*') && !at_cursor()) {
      star_ = true;
      ++pos_;
    } else {
      for (;;) {
        if (!is_plain_name(pos_) && !at_cursor()) {
          error(here(), selected.empty() ? "expected a column name or '*'" : "expected a column name");
          if (!is_keyword(pos_, keyword::from))
            return false;
          break; // a missing column before FROM: go on with the rest
        }
        reference ref;
        if (!read_reference(ref))
          return false;
        if (ref.name != none)
          selected.push_back(ref);
        if (is_punct(pos_, ',')) {
          ++pos_;
          continue;
        }
        break;
      }
    }
    return true;
  }

  // A reference at pos_; the completion token may stand for the name.
  consteval bool read_reference(reference& ref) {
    if (at_cursor()) {
      cursor_in_select_list_ = pos_++;
      return true;
    }
    const std::size_t first = pos_++;
    if (is_punct(pos_, '.')) {
      ref.qualifier = first;
      ++pos_;
      if (at_cursor()) {
        cursor_in_select_list_ = pos_++;
        return true;
      }
      if (!is_plain_name(pos_)) {
        error(here(), "expected a column name after '.'");
        return false;
      }
      ref.name = pos_++;
    } else {
      ref.name = first;
    }
    return true;
  }

  // `FROM table [AS alias]`. A missing FROM before a name is reported (with
  // the keyword to insert) and the parse goes on as if it were there.
  consteval bool from_clause() {
    if (at_cursor()) {
      offer_keywords({"FROM"});
      ++pos_;
    } else if (is_keyword(pos_, keyword::from)) {
      role(pos_++, mx::__semantic_token_kind::keyword);
    } else if (pos_ < n_) {
      if (!is_plain_name(pos_)) {
        error(t_[pos_], "expected FROM clause");
        return false;
      }
      // (A name there is taken for the table.)
      error(t_[pos_], "expected FROM clause", mx::__insert_after(t_[pos_ - 1], " FROM"));
    } else {
      error(last(), "expected FROM clause");
      return false;
    }
    if (at_cursor()) {
      offer_tables();
      ++pos_;
      return true;
    }
    if (!is_plain_name(pos_)) {
      error(here(), "expected a table name");
      return false;
    }
    table_at_ = pos_++;
    find_table();
    if (is_keyword(pos_, keyword::as)) {
      role(pos_++, mx::__semantic_token_kind::keyword);
      if (at_cursor()) {
        ++pos_; // the user is naming it
        return true;
      }
      if (!is_plain_name(pos_)) {
        error(here(), "expected an alias name");
        return false;
      }
      alias_at_ = pos_++;
      role(alias_at_, mx::__semantic_token_kind::variable, static_cast<unsigned>(mx::__semantic_token_modifier::declaration));
      if (table_known_)
        (void)mx::__refers_to(t_[alias_at_], table_.type);
    }
    if (at_cursor()) {
      offer_keywords({"WHERE", "ORDER"});
      ++pos_;
    }
    return true;
  }

  // The table named at table_at_, or the error saying there is none.
  consteval void find_table() {
    const std::string_view name = text_[table_at_];
    for (const table_entry& t : tables_) {
      if (t.name != name)
        continue;
      table_ = t;
      table_known_ = true;
      role(table_at_, mx::__semantic_token_kind::class_);
      (void)mx::__refers_to(t_[table_at_], t.type, true);
      const token user = t_[table_at_];
      const std::meta::info schema = schema_;
      anchors_ += ^^{ (void)sizeof([:\(schema):]::\(user)); };
      for (std::meta::info m : std::meta::nonstatic_data_members_of(t.type, std::meta::access_context::unchecked()))
        if (std::meta::has_identifier(m))
          columns_.push_back({m, std::meta::identifier_of(m), std::meta::type_of(m)});
      return;
    }
    if (completing())
      return;
    std::vector<std::string_view> names;
    for (const table_entry& t : tables_)
      names.push_back(t.name);
    const std::string_view near = macro_kit::closest(name, names);
    const std::string message = "unknown table '" + std::string(name) + "'";
    if (near.empty())
      error(t_[table_at_], message);
    else
      error(t_[table_at_], message + "; did you mean '" + std::string(near) + "'?",
            mx::__replace(t_[table_at_], t_[table_at_], std::define_static_string(near)));
  }

  // Checks the select list against the table, now that it is known.
  consteval void resolve_selected(const std::vector<reference>& selected) {
    if (cursor_in_select_list_ != none)
      offer_columns();
    if (!table_known_)
      return;
    if (star_) {
      for (std::size_t i = 0; i < columns_.size(); ++i)
        selected_members_.push_back(i);
      return;
    }
    for (const reference& ref : selected)
      if (std::size_t c = resolve(ref); c != none)
        selected_members_.push_back(c);
  }

  // The index in columns_ of the column a reference names, with its roles,
  // token references and anchor, or none after the error that says why not.
  // (Resolving is only asked when the table is known.)
  consteval std::size_t resolve(const reference& ref) {
    if (ref.qualifier != none)
      check_qualifier(ref.qualifier);
    const std::string_view name = text_[ref.name];
    for (std::size_t c = 0; c < columns_.size(); ++c) {
      if (columns_[c].name != name)
        continue;
      role(ref.name, mx::__semantic_token_kind::field);
      (void)mx::__refers_to(t_[ref.name], columns_[c].member, true);
      const std::meta::info table = table_.type;
      const token user = t_[ref.name];
      anchors_ += ^^{ (void)&[:\(table):]::\(user); };
      return c;
    }
    if (completing())
      return none;
    std::vector<std::string_view> names;
    for (const column_info& c : columns_)
      names.push_back(c.name);
    const std::string_view near = macro_kit::closest(name, names);
    const std::string message = "unknown column '" + std::string(name) + "' in '" + std::string(table_.name) + "'";
    if (near.empty())
      error(t_[ref.name], message);
    else
      error(t_[ref.name], message + "; did you mean '" + std::string(near) + "'?",
            mx::__replace(t_[ref.name], t_[ref.name], std::define_static_string(near)));
    return none;
  }

  // A qualifier is the alias, or the table's name when there is no alias (it
  // then refers to the table, as the name after FROM does). The alias refers
  // to the table too, not renamed through the query, and is linked to the
  // alias after AS.
  consteval void check_qualifier(std::size_t q) {
    const bool aliased = alias_at_ != none;
    const std::string_view expected = aliased ? text_[alias_at_] : table_.name;
    if (text_[q] == expected) {
      if (aliased) {
        role(q, mx::__semantic_token_kind::variable);
        (void)mx::__refers_to(t_[q], table_.type);
        (void)mx::__link(t_[q], t_[alias_at_]);
      } else {
        role(q, mx::__semantic_token_kind::class_);
        (void)mx::__refers_to(t_[q], table_.type, true);
      }
      return;
    }
    error(t_[q], "unknown alias '" + std::string(text_[q]) + "'",
          mx::__replace(t_[q], t_[q], std::define_static_string(std::string(expected))));
  }

  // After a predicate: the cursor may be where AND, OR or ORDER go.
  consteval bool after_predicate() {
    if (at_cursor()) {
      offer_keywords({"AND", "OR", "ORDER"});
      ++pos_;
    }
    return true;
  }

  // `ORDER BY reference [ASC | DESC]`.
  consteval bool order_clause() {
    role(pos_++, mx::__semantic_token_kind::keyword);
    if (at_cursor()) {
      offer_keywords({"BY"});
      ++pos_;
    } else if (is_keyword(pos_, keyword::by)) {
      role(pos_++, mx::__semantic_token_kind::keyword);
    } else {
      error(here(), "expected BY");
      return false;
    }
    reference ref;
    if (at_cursor()) {
      offer_columns();
      ++pos_;
      return true;
    }
    if (!is_plain_name(pos_)) {
      error(here(), "expected a column name");
      return false;
    }
    ref.name = pos_++;
    if (is_punct(pos_, '.') && is_plain_name(pos_ + 1)) {
      ref.qualifier = ref.name;
      ref.name = pos_ + 1;
      pos_ += 2;
    }
    bool descending = false;
    if (at_cursor()) {
      offer_keywords({"ASC", "DESC"});
      ++pos_;
    } else if (is_keyword(pos_, keyword::asc) || is_keyword(pos_, keyword::desc)) {
      descending = keyword_[pos_] == keyword::desc;
      role(pos_++, mx::__semantic_token_kind::keyword);
    }
    if (table_known_)
      if (std::size_t c = resolve(ref); c != none) {
        const std::meta::info member = columns_[c].member;
        order_ = descending ? ^^{ ::sql_lib::order_by<&[:\(member):], true> }
                            : ^^{ ::sql_lib::order_by<&[:\(member):], false> };
      }
    return true;
  }

  // ------------------------------------------------------------ predicates ----

  consteval predicate parse_or() {
    predicate left = parse_and();
    while (left.ok && is_keyword(pos_, keyword::or_)) {
      role(pos_++, mx::__semantic_token_kind::keyword);
      const predicate right = parse_and();
      if (!right.ok)
        return {};
      const token_sequence l = left.init;
      left.init = ^^{ ::sql_lib::or_{ \(l), \(right.init) } };
    }
    return left;
  }

  consteval predicate parse_and() {
    predicate left = parse_not();
    while (left.ok && is_keyword(pos_, keyword::and_)) {
      role(pos_++, mx::__semantic_token_kind::keyword);
      const predicate right = parse_not();
      if (!right.ok)
        return {};
      const token_sequence l = left.init;
      left.init = ^^{ ::sql_lib::and_{ \(l), \(right.init) } };
    }
    return left;
  }

  consteval predicate parse_not() {
    if (is_keyword(pos_, keyword::not_)) {
      role(pos_++, mx::__semantic_token_kind::keyword);
      const predicate inner = parse_not();
      if (!inner.ok)
        return {};
      return {^^{ ::sql_lib::negate(\(inner.init)) }, true};
    }
    if (is_punct(pos_, '(') && !at_cursor()) {
      const std::size_t close = match_[pos_];
      ++pos_;
      const predicate inner = parse_or();
      if (!inner.ok)
        return {};
      if (at_cursor()) {
        offer_keywords({"AND", "OR"});
        ++pos_;
      }
      if (pos_ != close) {
        error(here(), "expected ')'");
        return {};
      }
      ++pos_;
      return inner;
    }
    return comparison();
  }

  // `operand op operand`.
  consteval predicate comparison() {
    operand_info lhs;
    if (!read_operand(lhs))
      return {};
    // The operator: `<>` is the two tokens `<` and `>`.
    enum class op { eq, ne, lt, le, gt, ge };
    op which;
    if (at_cursor()) {
      ++pos_; // nothing to offer here
      return {};
    }
    if (pos_ >= n_) {
      error(last(), "expected a comparison operator");
      return {};
    }
    const std::string_view text = text_[pos_];
    if (text == "=") {
      which = op::eq;
    } else if (text == "<" && is_punct(pos_ + 1, '>') && macro_kit::touching(t_[pos_], t_[pos_ + 1])) {
      which = op::ne;
      ++pos_;
    } else if (text == "<") {
      which = op::lt;
    } else if (text == "<=") {
      which = op::le;
    } else if (text == ">") {
      which = op::gt;
    } else if (text == ">=") {
      which = op::ge;
    } else {
      error(t_[pos_], "expected a comparison operator");
      return {};
    }
    ++pos_;
    operand_info rhs;
    if (!read_operand(rhs))
      return {};
    check_types(lhs, rhs);
    const token_sequence l = lhs.init;
    const token_sequence r = rhs.init;
    switch (which) {
    case op::eq: return {^^{ ::sql_lib::eq{ \(l), \(r) } }, true};
    case op::ne: return {^^{ ::sql_lib::ne{ \(l), \(r) } }, true};
    case op::lt: return {^^{ ::sql_lib::lt{ \(l), \(r) } }, true};
    case op::le: return {^^{ ::sql_lib::le{ \(l), \(r) } }, true};
    case op::gt: return {^^{ ::sql_lib::gt{ \(l), \(r) } }, true};
    case op::ge: return {^^{ ::sql_lib::ge{ \(l), \(r) } }, true};
    }
    return {};
  }

  // The operand at pos_. A column that does not resolve still counts as an
  // operand (its error is reported), so the rest of the query is checked.
  consteval bool read_operand(operand_info& out) {
    if (at_cursor()) {
      offer_columns();
      ++pos_;
      return false;
    }
    if (pos_ >= n_) {
      error(last(), "expected a column, a literal or '{expression}'");
      return false;
    }
    const std::size_t i = pos_;
    if (is_punct(i, '{'))
      return read_parameter(out);
    if (is_name_at(i) && keyword_[i] == keyword::none)
      return read_column(out);
    const bool negative = is_punct(i, '-') && i + 1 < n_ && kind_[i + 1] == std::meta::token_kind::literal &&
                          is_digit_or_dot(text_[i + 1][0]);
    const std::size_t literal = negative ? i + 1 : i;
    if (literal < n_ && kind_[literal] == std::meta::token_kind::literal && literal != cursor_) {
      pos_ = literal + 1;
      return read_literal(negative, literal, out);
    }
    error(t_[i], "expected a column, a literal or '{expression}'");
    return false;
  }

  static consteval bool is_digit_or_dot(char c) { return (c >= '0' && c <= '9') || c == '.'; }

  consteval bool read_column(operand_info& out) {
    reference ref;
    ref.name = pos_++;
    if (is_punct(pos_, '.')) {
      if (pos_ + 1 < n_ && pos_ + 1 == cursor_) {
        offer_columns();
        pos_ += 2;
        return false;
      }
      if (!is_plain_name(pos_ + 1)) {
        pos_ += 1;
        error(here(), "expected a column name after '.'");
        return false;
      }
      ref.qualifier = ref.name;
      ref.name = pos_ + 1;
      pos_ += 2;
    }
    out.kind = operand_kind::column;
    out.at = ref.name;
    if (!table_known_) {
      out.init = ^^{ 0 };
      return true;
    }
    const std::size_t c = resolve(ref);
    if (c == none) {
      out.init = ^^{ 0 };
      return true;
    }
    out.column = c;
    const std::meta::info member = columns_[c].member;
    out.init = ^^{ ::sql_lib::col<&[:\(member):]>{} };
    return true;
  }

  // A number or a string literal; `negative` says the number follows a '-'.
  consteval bool read_literal(bool negative, std::size_t at, operand_info& out) {
    const token t = t_[at];
    out.at = at;
    if (text_[at][0] == '\'') {
      error(t, "string literals use double quotes");
      return false;
    }
    if (is_digit_or_dot(text_[at][0])) {
      out.kind = operand_kind::number;
      role(at, mx::__semantic_token_kind::number);
      if (macro_kit::integer_value(t))
        out.init = negative ? ^^{ ::sql_lib::lit<long long>{-\(t)} } : ^^{ ::sql_lib::lit<long long>{\(t)} };
      else if (macro_kit::number_value(t))
        out.init = negative ? ^^{ ::sql_lib::lit<double>{-\(t)} } : ^^{ ::sql_lib::lit<double>{\(t)} };
      else {
        error(t, "invalid number '" + std::string(text_[at]) + "'");
        return false;
      }
      return true;
    }
    if (macro_kit::string_value(t)) {
      out.kind = operand_kind::string;
      role(at, mx::__semantic_token_kind::string);
      out.init = ^^{ ::sql_lib::lit<::std::string_view>{\(t)} };
      return true;
    }
    error(t, "expected a string literal");
    return false;
  }

  // `{expression}`: its value is a variable declared first in the expansion,
  // initialized from the expression in parentheses (an editor completing
  // inside the expression then finds it where ordinary code completion
  // works, and an error in it is reported once, not again at each use); the
  // parameter holds its type and a move of it.
  consteval bool read_parameter(operand_info& out) {
    const std::size_t open = pos_;
    const std::size_t close = match_[open];
    pos_ = close + 1;
    out.kind = operand_kind::parameter;
    out.at = open;
    if (close == open + 1) {
      error(t_[open], "expected an expression in '{}'");
      return false;
    }
    const token_sequence expression = ts_.subseq(open + 1, close - open - 1);
    const token alias = std::meta::id("sql_param_", parameter_count_++);
    values_ += ^^{ auto \(alias) = (\(expression)); };
    out.init = ^^{ ::sql_lib::param<decltype(\(alias))>{::std::move(\(alias))} };
    return true;
  }

  // A column compares with a number when it is arithmetic or an enumeration,
  // with a string when it converts to std::string_view; two literals compare
  // when both are numbers or both strings.
  consteval void check_types(const operand_info& a, const operand_info& b) {
    const bool a_column = a.kind == operand_kind::column && a.column != none;
    const bool b_column = b.kind == operand_kind::column && b.column != none;
    if (a_column != b_column) {
      const operand_info& column = a_column ? a : b;
      const operand_info& other = a_column ? b : a;
      if (other.kind == operand_kind::number || other.kind == operand_kind::string) {
        const std::meta::info type = columns_[column.column].type;
        const bool numeric = std::meta::is_arithmetic_type(type) || std::meta::is_enum_type(type);
        const bool texty = std::meta::is_convertible_type(type, ^^std::string_view);
        if (other.kind == operand_kind::number ? numeric : texty)
          return;
        const std::string name(text_[column.at]);
        const std::string display = type_name(type);
        error(t_[other.at], "cannot compare column '" + name + "' of type '" + display + "' with " +
                                (other.kind == operand_kind::number ? "a number" : "a string literal"));
        note(columns_[column.column].member, "column '" + name + "' declared as '" + display + "'");
      }
      return;
    }
    const auto literal = [](const operand_info& o) {
      return o.kind == operand_kind::number || o.kind == operand_kind::string;
    };
    if (literal(a) && literal(b) && a.kind != b.kind)
      error(t_[b.at], "cannot compare a number with a string literal");
  }

  // ----------------------------------------------------------- the result ----

  consteval token_sequence column_list() const {
    token_sequence out;
    bool first = true;
    for (std::size_t c : selected_members_) {
      const std::meta::info member = columns_[c].member;
      if (!first)
        out += ^^{ , };
      first = false;
      out += ^^{ &[:\(member):] };
    }
    return out;
  }
};

} // namespace detail
} // namespace sql_lib

// The query is checked against the structs of the namespace Schema:
// sql!<^^shop>(SELECT ...). (A default argument: without one, sql!<^^shop>()
// is refused before the macro runs, as "no matching function".)
template <std::meta::info Schema>
__macro sql(std::meta::token_sequence q = ^^{}) {
  if (q.empty()) {
    std::constexpr_error_str("sql", "sql! expects a query");
    return ^^{ 0 };
  }
  sql_lib::detail::parser parse(Schema, q);
  parse.parse();
  // While completing, a query that did not resolve expands to what the
  // user's C++ in it needs, and nothing else.
  if (parse.completing() && (parse.failed() || !parse.resolved()))
    return parse.parameters_only();
  if (parse.failed())
    return ^^{ 0 };
  return parse.expansion();
}

#endif // SQL_H
