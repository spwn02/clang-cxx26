// html!: HTML markup written as C++ tokens becomes a std::string.
//
//   std::string page = html!(
//     <ul class="items" data-count={ items.size() }>
//       <li>"Tom's page"</li>
//       <li class="active">{ name }</li>
//       <br/>
//     </ul>);
//   // <ul class="items" data-count="2"><li>Tom&#39;s page</li>...<br></ul>
//
// Text and attribute values are string literals (text is escaped, adjacent
// literals are one text); `{ expression }` is a hole, evaluated once, in
// order, formatted with std::format("{}") and escaped. Attribute names may be
// C++ keywords (class, for) or dashed (data-id, aria-label). A boolean
// attribute has no value (`disabled`); a void element (`<br>`, `<img ...>`)
// has no end tag and may be written with a slash; `<div/>` is an empty
// element. Several top-level nodes are allowed. html!() is the empty string.
// Tags and attributes are checked against html_lib::tags and html_lib::attrs
// (data-* and aria-* are always accepted); an unknown tag is an error, an
// unknown attribute a warning, both with a "did you mean" fix-it.
//
// The fixed markup is escaped while the macro runs and becomes adjacent string
// literals, which the compiler concatenates into one for each run between
// holes; the expansion appends these and the holes, in order, to a
// std::string. Each known tag name, of a start or an end tag, refers to its
// object in html_lib::tag, and each known attribute name to its object in
// html_lib::attr, so the editor can show their documentation (the macro does
// not rename them through the markup). The name of an end tag is linked to
// the name of the start tag it closes: going to the definition of the end tag
// reaches the start tag, and renaming either renames both. Completing a tag
// name inserts the end tag too, when nothing of the start tag follows. A hole
// is spliced in parentheses, with the user's locations, so ordinary C++
// completion and highlighting work inside it.

#ifndef HTML_H
#define HTML_H

#include <meta>
#include <__meta/token_locations.h>

#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "macro_kit.h"

namespace html_lib {

struct tag_info {
  std::string_view name, doc;
  bool is_void;
};

// `tags` lists the tags the attribute belongs to, separated by spaces; it is
// empty for a global attribute.
struct attr_info {
  std::string_view name, doc;
  std::string_view tags;
};

// One documented object for each tag (the tag names of an invocation refer to
// them).
namespace tag {
/// The html element: the root of a document.
inline constexpr tag_info html{"html", "The html element: the root of a document.", false};
/// The head element: the metadata of a document.
inline constexpr tag_info head{"head", "The head element: the metadata of a document.", false};
/// The body element: the content of a document.
inline constexpr tag_info body{"body", "The body element: the content of a document.", false};
/// The title element: the title of a document.
inline constexpr tag_info title{"title", "The title element: the title of a document.", false};
/// The meta element: metadata (a void element).
inline constexpr tag_info meta{"meta", "The meta element: metadata (a void element).", true};
/// The link element: a link to an external resource (a void element).
inline constexpr tag_info link{"link", "The link element: a link to an external resource (a void element).", true};
/// The div element: a generic block container.
inline constexpr tag_info div{"div", "The div element: a generic block container.", false};
/// The span element: a generic inline container.
inline constexpr tag_info span{"span", "The span element: a generic inline container.", false};
/// The p element: a paragraph.
inline constexpr tag_info p{"p", "The p element: a paragraph.", false};
/// The a element: a hyperlink.
inline constexpr tag_info a{"a", "The a element: a hyperlink.", false};
/// The img element: an image (a void element).
inline constexpr tag_info img{"img", "The img element: an image (a void element).", true};
/// The br element: a line break (a void element).
inline constexpr tag_info br{"br", "The br element: a line break (a void element).", true};
/// The hr element: a thematic break (a void element).
inline constexpr tag_info hr{"hr", "The hr element: a thematic break (a void element).", true};
/// The ul element: an unordered list.
inline constexpr tag_info ul{"ul", "The ul element: an unordered list.", false};
/// The ol element: an ordered list.
inline constexpr tag_info ol{"ol", "The ol element: an ordered list.", false};
/// The li element: a list item.
inline constexpr tag_info li{"li", "The li element: a list item.", false};
/// The h1 element: a top-level heading.
inline constexpr tag_info h1{"h1", "The h1 element: a top-level heading.", false};
/// The h2 element: a second-level heading.
inline constexpr tag_info h2{"h2", "The h2 element: a second-level heading.", false};
/// The h3 element: a third-level heading.
inline constexpr tag_info h3{"h3", "The h3 element: a third-level heading.", false};
/// The table element: a table.
inline constexpr tag_info table{"table", "The table element: a table.", false};
/// The tr element: a table row.
inline constexpr tag_info tr{"tr", "The tr element: a table row.", false};
/// The td element: a table data cell.
inline constexpr tag_info td{"td", "The td element: a table data cell.", false};
/// The th element: a table header cell.
inline constexpr tag_info th{"th", "The th element: a table header cell.", false};
/// The form element: a form.
inline constexpr tag_info form{"form", "The form element: a form.", false};
/// The input element: a form control (a void element).
inline constexpr tag_info input{"input", "The input element: a form control (a void element).", true};
/// The button element: a button.
inline constexpr tag_info button{"button", "The button element: a button.", false};
/// The label element: the caption of a form control.
inline constexpr tag_info label{"label", "The label element: the caption of a form control.", false};
/// The select element: a drop-down list.
inline constexpr tag_info select{"select", "The select element: a drop-down list.", false};
/// The option element: an item of a select.
inline constexpr tag_info option{"option", "The option element: an item of a select.", false};
/// The textarea element: a multi-line text control.
inline constexpr tag_info textarea{"textarea", "The textarea element: a multi-line text control.", false};
/// The pre element: preformatted text.
inline constexpr tag_info pre{"pre", "The pre element: preformatted text.", false};
/// The code element: a fragment of code.
inline constexpr tag_info code{"code", "The code element: a fragment of code.", false};
/// The em element: emphasized text.
inline constexpr tag_info em{"em", "The em element: emphasized text.", false};
/// The strong element: text of strong importance.
inline constexpr tag_info strong{"strong", "The strong element: text of strong importance.", false};
} // namespace tag

inline constexpr std::array<tag_info, 34> tags{
    tag::html,
    tag::head,
    tag::body,
    tag::title,
    tag::meta,
    tag::link,
    tag::div,
    tag::span,
    tag::p,
    tag::a,
    tag::img,
    tag::br,
    tag::hr,
    tag::ul,
    tag::ol,
    tag::li,
    tag::h1,
    tag::h2,
    tag::h3,
    tag::table,
    tag::tr,
    tag::td,
    tag::th,
    tag::form,
    tag::input,
    tag::button,
    tag::label,
    tag::select,
    tag::option,
    tag::textarea,
    tag::pre,
    tag::code,
    tag::em,
    tag::strong};

// One documented object for each attribute (the attribute names of an
// invocation refer to them). A name that is a C++ keyword takes a trailing
// '_' (class_, for_).
namespace attr {
/// The class attribute: a space-separated list of classes.
inline constexpr attr_info class_{"class", "A space-separated list of classes.", ""};
/// The id attribute: the unique identifier of the element.
inline constexpr attr_info id{"id", "The unique identifier of the element.", ""};
/// The style attribute: inline CSS.
inline constexpr attr_info style{"style", "Inline CSS.", ""};
/// The title attribute: advisory text, shown as a tooltip.
inline constexpr attr_info title{"title", "Advisory text, shown as a tooltip.", ""};
/// The lang attribute: the language of the content.
inline constexpr attr_info lang{"lang", "The language of the content.", ""};
/// The dir attribute: the text direction, ltr, rtl or auto.
inline constexpr attr_info dir{"dir", "The text direction: ltr, rtl or auto.", ""};
/// The hidden attribute: hides the element (a boolean attribute).
inline constexpr attr_info hidden{"hidden", "Hides the element (a boolean attribute).", ""};
/// The tabindex attribute: the position of the element in the tab order.
inline constexpr attr_info tabindex{"tabindex", "The position of the element in the tab order.", ""};
/// The href attribute: the address of the link.
inline constexpr attr_info href{"href", "The address of the link.", "a link"};
/// The target attribute: where to open the link.
inline constexpr attr_info target{"target", "Where to open the link.", "a"};
/// The rel attribute: the relationship of the link to this document.
inline constexpr attr_info rel{"rel", "The relationship of the link to this document.", "a link"};
/// The src attribute: the address of the image.
inline constexpr attr_info src{"src", "The address of the image.", "img"};
/// The alt attribute: the text that replaces the image.
inline constexpr attr_info alt{"alt", "The text that replaces the image.", "img"};
/// The width attribute: the width in pixels.
inline constexpr attr_info width{"width", "The width in pixels.", "img"};
/// The height attribute: the height in pixels.
inline constexpr attr_info height{"height", "The height in pixels.", "img"};
/// The type attribute: the type of the control.
inline constexpr attr_info type{"type", "The type of the control.", "input button"};
/// The name attribute: the name of the control, or of the metadata.
inline constexpr attr_info name{"name", "The name of the control, or of the metadata.", "input meta"};
/// The value attribute: the value of the control.
inline constexpr attr_info value{"value", "The value of the control.", "input"};
/// The placeholder attribute: a hint shown in an empty control.
inline constexpr attr_info placeholder{"placeholder", "A hint shown in an empty control.", "input"};
/// The disabled attribute: disables the control (a boolean attribute).
inline constexpr attr_info disabled{"disabled", "Disables the control (a boolean attribute).", "input button"};
/// The checked attribute: checks the control (a boolean attribute).
inline constexpr attr_info checked{"checked", "Checks the control (a boolean attribute).", "input"};
/// The action attribute: the address the form is sent to.
inline constexpr attr_info action{"action", "The address the form is sent to.", "form"};
/// The method attribute: the HTTP method of the form, get or post.
inline constexpr attr_info method{"method", "The HTTP method of the form: get or post.", "form"};
/// The for attribute: the id of the control the label is for.
inline constexpr attr_info for_{"for", "The id of the control the label is for.", "label"};
/// The charset attribute: the character encoding of the document.
inline constexpr attr_info charset{"charset", "The character encoding of the document.", "meta"};
/// The content attribute: the value of the metadata.
inline constexpr attr_info content{"content", "The value of the metadata.", "meta"};
/// The colspan attribute: the number of columns the cell spans.
inline constexpr attr_info colspan{"colspan", "The number of columns the cell spans.", "td th"};
/// The rowspan attribute: the number of rows the cell spans.
inline constexpr attr_info rowspan{"rowspan", "The number of rows the cell spans.", "td th"};
} // namespace attr

inline constexpr std::array<attr_info, 28> attrs{
    attr::class_,
    attr::id,
    attr::style,
    attr::title,
    attr::lang,
    attr::dir,
    attr::hidden,
    attr::tabindex,
    attr::href,
    attr::target,
    attr::rel,
    attr::src,
    attr::alt,
    attr::width,
    attr::height,
    attr::type,
    attr::name,
    attr::value,
    attr::placeholder,
    attr::disabled,
    attr::checked,
    attr::action,
    attr::method,
    attr::for_,
    attr::charset,
    attr::content,
    attr::colspan,
    attr::rowspan};

// text with &, <, >, " and ' replaced by their entities, appended to out.
// (Runs of ordinary characters are appended whole: a character at a time is
// costly at macro time.)
constexpr void append_escaped_text(std::string& out, std::string_view text) {
  std::size_t from = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    std::string_view entity;
    switch (text[i]) {
    case '&': entity = "&amp;"; break;
    case '<': entity = "&lt;"; break;
    case '>': entity = "&gt;"; break;
    case '"': entity = "&quot;"; break;
    case '\'': entity = "&#39;"; break;
    default: continue;
    }
    out.append(text.substr(from, i - from));
    out.append(entity);
    from = i + 1;
  }
  out.append(text.substr(from));
}

// value formatted with std::format("{}"), escaped, appended to out.
template <class T>
constexpr void append_escaped(std::string& out, const T& value) {
  append_escaped_text(out, std::format("{}", value));
}


namespace detail {

namespace mx = std::meta::__x;
using std::meta::token;
using std::meta::token_sequence;

// ---------------------------------------------------------------- tables ----

// The entries of a table by name: for each first character, the entries that
// start with it. Built when the header is compiled; a lookup at macro time is
// a few comparisons (a std::map lookup costs the evaluator far more).
template <class Info, std::size_t N>
struct name_index {
  std::array<signed char, 256> head{};
  std::array<signed char, N> next{};

  constexpr explicit name_index(const std::array<Info, N>& table) {
    head.fill(-1);
    for (std::size_t i = N; i-- > 0;) {
      const auto c = static_cast<unsigned char>(table[i].name[0]);
      next[i] = head[c];
      head[c] = static_cast<signed char>(i);
    }
  }

  constexpr const Info* find(const std::array<Info, N>& table, std::string_view name) const {
    if (name.empty())
      return nullptr;
    for (int k = head[static_cast<unsigned char>(name[0])]; k >= 0; k = next[k])
      if (table[k].name.size() == name.size() && table[k].name == name)
        return &table[k];
    return nullptr;
  }
};

inline constexpr name_index<tag_info, tags.size()> tag_index{tags};
inline constexpr name_index<attr_info, attrs.size()> attr_index{attrs};

// The documented object of each entry of a table (tag::<name>, attr::<name>),
// at the entry's index: the members of the namespace, matched by the name
// each object holds. Found once, when the header is compiled.
template <class Info, std::size_t N>
consteval std::array<std::meta::info, N> objects_of(std::meta::info ns, const std::array<Info, N>& table,
                                                    const name_index<Info, N>& index) {
  std::array<std::meta::info, N> out{};
  for (std::meta::info m : std::meta::members_of(ns, std::meta::access_context::unchecked()))
    // The objects are const. The type is compared without its cv-qualifiers
    // because ^^const Info in a template loses them (#667).
    if (std::meta::is_variable(m) && std::meta::remove_cv(std::meta::type_of(m)) == ^^Info)
      if (const Info* entry = index.find(table, std::meta::extract<Info>(m).name))
        out[entry - table.data()] = m;
  return out;
}

// Every entry of a table has its object: one without would make __refers_to
// record nothing for the tag or attribute, silently.
template <std::size_t N>
consteval bool all_found(const std::array<std::meta::info, N>& objects) {
  for (std::meta::info m : objects)
    if (m == std::meta::info{})
      return false;
  return true;
}

inline constexpr std::array<std::meta::info, tags.size()> tag_objects = objects_of(^^::html_lib::tag, tags, tag_index);
inline constexpr std::array<std::meta::info, attrs.size()> attr_objects =
    objects_of(^^::html_lib::attr, attrs, attr_index);
static_assert(all_found(tag_objects), "an entry of tags has no html_lib::tag object");
static_assert(all_found(attr_objects), "an entry of attrs has no html_lib::attr object");

consteval const tag_info* find_tag(std::string_view name) { return tag_index.find(tags, name); }

// The attribute is for the tag (or for every tag).
consteval bool belongs(const attr_info& a, std::string_view tag_name) {
  if (a.tags.empty())
    return true;
  std::size_t i = 0;
  while (i < a.tags.size()) {
    std::size_t end = a.tags.find(' ', i);
    if (end == std::string_view::npos)
      end = a.tags.size();
    if (a.tags.substr(i, end - i) == tag_name)
      return true;
    i = end + 1;
  }
  return false;
}

// An element that is open: its tag name (as written; info is null for a tag
// that is not known) and the token of its name.
struct open_element {
  std::string_view name;
  const tag_info* info;
  token at;
};

// The first token of an attribute of the current start tag, and the index
// after its name, for the duplicate check.
struct seen_attribute {
  std::size_t first;
  std::size_t after;
};

// ------------------------------------------------------------- the parser ----

// The parse of one invocation, which also writes the code it expands to.
// Each function reports its own errors, at the token at fault, and goes on,
// so that every error is reported at once; `failed()` says whether any was.
// While the editor is completing nothing is reported (an unfinished input is
// not an error), an unfinished start tag or element counts as closed, and
// the candidates for the token at the cursor are offered.
//
// The fixed markup is not built as text: it is a run of string literal
// tokens (the user's own literal tokens, where they need no escaping, and
// the tag and attribute names), which the compiler concatenates. This keeps
// the macro's evaluation cheap: the evaluator pays dearly for every
// std::string operation, and a large input has many tokens.
class parser {
public:
  consteval explicit parser(token_sequence ts)
      : ts_(ts), t_(ts.begin(), ts.size()), n_(ts.size()), cursor_(ts.size()) {
    for (std::size_t i = 0; i < n_; ++i)
      if (mx::__is_completion(t_[i]))
        cursor_ = i;
    // The name of the variable the string is built in: one for each
    // invocation (an html! in a hole is another invocation, and would
    // shadow it): its position and its size.
    const auto where = mx::__token_begin(t_[0]);
    out_ = std::meta::id("html_out_" + std::to_string(where.line()) + "_" + std::to_string(where.column()) + "_" +
                         std::to_string(n_));
  }

  consteval void parse() {
    std::size_t i = 0;
    while (i < n_)
      i = parse_node(i);
    close_unclosed();
  }

  consteval bool failed() const { return failed_; }

  // The recovery of a failed invocation: a do expression with the holes,
  // each once and in order and each a statement of its own, that yields the
  // type the expansion has. (Clang parses it, so the holes are highlighted and
  // their own errors reported. A hole with an error drops only its own
  // statement; in one comma expression it would drop every hole.)
  consteval token_sequence recovery() const {
    const token_sequence holes = holes_;
    return ^^{ do { \(holes) do_return ::std::string(); } };
  }

  consteval bool completing() const { return cursor_ < n_; }

  // The expansion: the string, built by appending the fixed markup and the
  // holes in order.
  consteval token_sequence expansion() {
    flush();
    const token out = out_;
    const token_sequence body = body_;
    return ^^{ do {
      ::std::string \(out);
      \(body)
      do_return ::std::string(::std::move(\(out)));
    } };
  }

private:
  token_sequence ts_;
  std::span<const token> t_;
  std::size_t n_;
  std::size_t cursor_;             // the completion token, or n_
  token out_;                      // the name of the result variable
  std::vector<open_element> open_;
  std::array<seen_attribute, 16> seen_; // the attributes of the start tag being read
  std::size_t seen_count_ = 0;          // (a start tag with more has the duplicates of the first 16 reported)
  token_sequence run_;               // string literals of the markup not yet appended
  token_sequence body_;              // the appends, in order
  token_sequence holes_;             // (void)(<hole>); for each hole, in order
  bool closed_by_joined_ = false; // the start tag ended in the '>' of a '=>'
  bool failed_ = false;

  // ---------------------------------------------------------- diagnostics ----

  consteval void error(token at, std::string message, mx::__diagnostic_fixit fix = {}) {
    failed_ = true;
    if (!completing())
      (void)mx::__error(at, message, fix);
  }

  consteval void note(token at, std::string message) {
    if (!completing())
      (void)mx::__note(at, message);
  }

  consteval void role(std::size_t i, mx::__semantic_token_kind kind) { (void)mx::__role(t_[i], kind); }
  consteval void bracket(std::size_t i) { role(i, mx::__semantic_token_kind::bracket); }

  // Token i names the documented object of a known tag or attribute. (Not
  // renamed through the markup: renaming html_lib::tag::ul does not rewrite
  // <ul>.)
  consteval void refers_to(std::size_t i, const tag_info* info) {
    (void)mx::__refers_to(t_[i], tag_objects[info - tags.data()]);
  }
  consteval void refers_to(std::size_t i, const attr_info* info) {
    (void)mx::__refers_to(t_[i], attr_objects[info - attrs.data()]);
  }

  // ------------------------------------------------------------ the tokens ----

  consteval std::string_view spelling(std::size_t i) const { return std::meta::stringize(t_[i]); }
  // Token i is that punctuation. (Compared as tokens: far cheaper for the
  // evaluator than comparing spellings, and a large input has many tokens.)
  consteval bool is_lt(std::size_t i) const { return i < n_ && t_[i] == ^^{ < }; }
  consteval bool is_gt(std::size_t i) const { return i < n_ && t_[i] == ^^{ > }; }
  consteval bool is_slash(std::size_t i) const { return i < n_ && t_[i] == ^^{ / }; }
  consteval bool is_eq(std::size_t i) const { return i < n_ && t_[i] == ^^{ = }; }
  consteval bool is_minus(std::size_t i) const { return i < n_ && t_[i] == ^^{ - }; }
  consteval bool is_lbrace(std::size_t i) const {
    if (i >= n_)
      return false;
    const std::string_view text = spelling(i);
    return text.size() == 1 && text[0] == '{';
  }

  // The '}' that closes the '{' at i. (The compiler has matched the
  // brackets of the invocation, so there is one.)
  consteval std::size_t close_of(std::size_t i) const {
    std::size_t depth = 1;
    for (std::size_t k = i + 1; k < n_; ++k) {
      const std::string_view text = spelling(k);
      if (text.size() != 1)
        continue;
      if (text[0] == '{')
        ++depth;
      else if (text[0] == '}' && --depth == 0)
        return k;
    }
    return n_ - 1;
  }

  // The tokens first..last as written: a space where the user left one.
  consteval std::string text_of(std::size_t first, std::size_t last) const {
    std::string out(spelling(first));
    for (std::size_t i = first + 1; i <= last; ++i) {
      if (!macro_kit::touching(t_[i - 1], t_[i]))
        out += ' ';
      out += spelling(i);
    }
    return out;
  }

  // The index after the start or end tag that is broken at i: past the next
  // '>' (not past a '<').
  consteval std::size_t skip_tag(std::size_t i) const {
    while (i < n_ && !is_gt(i) && !is_lt(i))
      i = is_lbrace(i) ? close_of(i) + 1 : i + 1;
    return is_gt(i) ? i + 1 : i;
  }

  // ----------------------------------------------------------- the output ----

  // The run of string literals so far becomes one append.
  consteval void flush() {
    if (run_.empty())
      return;
    const token out = out_;
    const token_sequence run = run_;
    body_ += ^^{ \(out) += \(run); };
    run_ = token_sequence();
  }

  // The string literal at i as markup: the user's own token when it needs
  // no escaping (no backslash, and none of & < > '), else the escaped text
  // as a new literal. False (nothing appended) when it is not a string
  // literal.
  consteval bool emit_literal(std::size_t i) {
    const std::string_view spelled = spelling(i);
    const std::size_t size = spelled.size();
    if (size >= 2 && spelled.front() == '"' && spelled.back() == '"') {
      // (A loop over the characters: for the short strings of markup it
      // costs the evaluator less than a search for each of the five.)
      const char* chars = spelled.data();
      std::size_t k = 1;
      while (k + 1 < size && chars[k] != '\\' && chars[k] != '&' && chars[k] != '<' && chars[k] != '>' &&
             chars[k] != '\'')
        ++k;
      if (k + 1 >= size) {
        run_ += t_[i];
        return true;
      }
    }
    std::optional<std::string> value = macro_kit::string_value(t_[i]);
    if (!value)
      return false;
    std::string escaped;
    append_escaped_text(escaped, *value);
    run_ += std::meta::tokenize(macro_kit::quote(escaped));
    return true;
  }

  // The hole at '{' i: its expression, as an append of its formatted,
  // escaped value. Returns the index after the '}'. An empty hole is an
  // error.
  consteval std::size_t hole(std::size_t i) {
    const std::size_t close = close_of(i);
    if (close == i + 1) {
      error(t_[i], "expected an expression in { }");
    } else {
      const token_sequence expression = ts_.subseq(i + 1, close - i - 1);
      flush();
      const token out = out_;
      body_ += ^^{ ::html_lib::append_escaped(\(out), (\(expression))); };
      holes_ += ^^{ (void)(\(expression)); };
    }
    return close + 1;
  }

  // -------------------------------------------------------------- the nodes ----

  consteval std::size_t parse_node(std::size_t i) {
    if (i == cursor_)
      return i + 1; // the cursor in a text position: nothing to offer
    if (is_lt(i))
      return is_slash(i + 1) ? end_tag(i) : start_tag(i);
    if (is_lbrace(i))
      return hole(i);
    return text(i);
  }

  // A string literal is text; anything else is reported, as one run.
  consteval std::size_t text(std::size_t i) {
    if (emit_literal(i))
      return i + 1;
    std::size_t end = i + 1;
    while (end < n_ && end != cursor_ && !is_lt(end) && !is_lbrace(end) && !macro_kit::string_value(t_[end]))
      ++end;
    const std::string spelled = text_of(i, end - 1);
    mx::__diagnostic_fixit fix{};
    if (spelled.find('"') == std::string::npos)
      fix = mx::__replace(t_[i], t_[end - 1], std::define_static_string(macro_kit::quote(spelled)));
    failed_ = true;
    if (!completing()) {
      if (end - 1 == i)
        (void)mx::__error(t_[i], "text must be a string literal", fix);
      else
        (void)mx::__error(t_[i], t_[end - 1], "text must be a string literal", fix);
    }
    return end;
  }

  // ------------------------------------------------------------ start tags ----

  // The start tag at '<' i, up to and including its '>' (or '/>').
  consteval std::size_t start_tag(std::size_t i) {
    bracket(i);
    const std::size_t name_at = i + 1;
    if (name_at >= n_) {
      error(t_[i], "expected a tag name");
      return n_;
    }
    if (name_at == cursor_) {
      offer_tags(name_at);
      return skip_tag(name_at + 1);
    }
    if (!macro_kit::is_name(t_[name_at])) {
      error(t_[name_at], "expected a tag name");
      return skip_tag(name_at);
    }
    const std::string_view name = spelling(name_at);
    const tag_info* info = find_tag(name);
    if (info) {
      role(name_at, mx::__semantic_token_kind::class_);
      refers_to(name_at, info);
    } else {
      report_unknown_tag(name_at, name);
    }
    run_ += std::meta::str_lit("<", name);
    seen_count_ = 0;
    std::size_t j = name_at + 1;
    closed_by_joined_ = false;
    while (j < n_ && !is_gt(j) && !is_slash(j) && !is_lt(j) && !closed_by_joined_)
      j = attribute(j, name, info != nullptr);
    bool self_closing = false;
    bool unterminated = false;
    if (closed_by_joined_) {
      // (closed above)
    } else if (is_slash(j)) {
      bracket(j);
      if (is_gt(j + 1)) {
        bracket(j + 1);
        self_closing = true;
        j += 2;
      } else {
        error(t_[j], "expected '>' after '/'");
        ++j;
      }
    } else if (is_gt(j)) {
      bracket(j);
      ++j;
    } else {
      // (Reported once, here: the element is not also reported as unclosed.)
      error(t_[name_at], "start tag <" + std::string(name) + "> is not closed; expected '>'",
            mx::__insert_after(t_[j - 1], ">"));
      unterminated = true;
    }
    if (info && info->is_void) {
      run_ += ^^{ ">" };
    } else if (self_closing) {
      run_ += std::meta::str_lit("></", name, ">");
    } else {
      run_ += ^^{ ">" };
      if (!unterminated)
        open_.push_back({name, info, t_[name_at]});
    }
    return j;
  }

  consteval void report_unknown_tag(std::size_t at, std::string_view name) {
    std::vector<std::string_view> names;
    for (const tag_info& t : tags)
      names.push_back(t.name);
    const std::string_view near = macro_kit::closest(name, names);
    const std::string message = "unknown tag '" + std::string(name) + "'";
    if (near.empty())
      error(t_[at], message);
    else
      error(t_[at], message + "; did you mean '" + std::string(near) + "'?", mx::__replace(t_[at], t_[at], near));
  }

  // ------------------------------------------------------------ attributes ----

  // The index after the attribute name at i: a name, joined with any touching
  // '-' and names after it (data-id).
  consteval std::size_t name_end(std::size_t i) const {
    std::size_t j = i + 1;
    while (j + 1 < n_ && is_minus(j) && macro_kit::is_name(t_[j + 1]) && macro_kit::touching(t_[j - 1], t_[j]) &&
           macro_kit::touching(t_[j], t_[j + 1]))
      j += 2;
    return j;
  }

  // The names at [a, a_after) and [b, b_after) are the same.
  consteval bool same_name(std::size_t a, std::size_t a_after, std::size_t b, std::size_t b_after) const {
    if (a_after - a != b_after - b)
      return false;
    for (std::size_t k = 0; k < a_after - a; ++k)
      if (spelling(a + k) != spelling(b + k))
        return false;
    return true;
  }

  // The attribute at i: its name, and `= value` when there is one. `check` is
  // false when the tag is unknown (already reported). Returns the index after.
  consteval std::size_t attribute(std::size_t i, std::string_view tag_name, bool check) {
    if (i == cursor_) {
      offer_attributes(t_[i], tag_name);
      return i + 1;
    }
    if (!macro_kit::is_name(t_[i])) {
      error(t_[i], "expected an attribute name");
      return is_lbrace(i) ? close_of(i) + 1 : i + 1;
    }
    const std::size_t after = name_end(i);
    const bool dashed = after > i + 1;
    const std::string_view first = spelling(i);
    const attr_info* a = nullptr; // (a dashed name has no object)
    bool known;
    if (dashed) {
      known = first == "data" || first == "aria";
    } else {
      a = attr_index.find(attrs, first);
      known = a && belongs(*a, tag_name);
    }
    if (known) {
      for (std::size_t k = i; k < after; ++k)
        role(k, mx::__semantic_token_kind::field);
      if (a)
        refers_to(i, a);
    } else if (check) {
      report_unknown_attribute(i, after - 1, tag_name);
    }

    if (dashed) {
      run_ += ^^{ " " };
      for (std::size_t k = i; k < after; ++k)
        run_ += std::meta::str_lit(spelling(k));
    } else {
      run_ += std::meta::str_lit(" ", first);
    }

    std::size_t last = after - 1; // the last token of the attribute
    std::size_t next = after;
    if (is_eq(after)) {
      next = value(after, last);
    } else if (after < n_ && spelling(after) == "=>") {
      // '=' and '>' lexed as one token: a missing value, and the '>' ends the
      // start tag.
      role(after, mx::__semantic_token_kind::operator_);
      error(t_[after], "attribute value must be a string literal or { expression }");
      closed_by_joined_ = true;
      next = after + 1;
    }
    for (std::size_t k = 0; k < seen_count_; ++k) {
      if (same_name(seen_[k].first, seen_[k].after, i, after)) {
        // Removing the attribute and the space before it: a range starts at
        // a token, so the previous token is replaced by itself, alone.
        error(t_[i], "duplicate attribute '" + text_of(i, after - 1) + "'",
              mx::__replace(t_[i - 1], t_[last], spelling(i - 1)));
        note(t_[seen_[k].first], "first given here");
        break;
      }
    }
    if (seen_count_ < seen_.size())
      seen_[seen_count_++] = {i, after};
    return next;
  }

  // The value after the '=' at eq: a string literal or a hole. Sets `last`
  // to the attribute's last token and returns the index after it.
  consteval std::size_t value(std::size_t eq, std::size_t& last) {
    role(eq, mx::__semantic_token_kind::operator_);
    last = eq;
    const std::size_t v = eq + 1;
    const char* message = "attribute value must be a string literal or { expression }";
    if (v >= n_ || is_gt(v) || is_slash(v) || is_lt(v)) {
      error(t_[eq], message);
      return v;
    }
    last = v;
    if (v == cursor_)
      return v + 1;
    if (is_lbrace(v)) {
      run_ += ^^{ "=\"" };
      const std::size_t next = hole(v);
      last = next - 1;
      run_ += ^^{ "\"" };
      return next;
    }
    run_ += ^^{ "=\"" };
    if (emit_literal(v)) {
      run_ += ^^{ "\"" };
    } else {
      const std::string spelled(spelling(v));
      mx::__diagnostic_fixit fix{};
      if (spelled.find('"') == std::string::npos)
        fix = mx::__replace(t_[v], t_[v], std::define_static_string(macro_kit::quote(spelled)));
      error(t_[v], message, fix);
    }
    return v + 1;
  }

  consteval void report_unknown_attribute(std::size_t first, std::size_t last, std::string_view tag_name) {
    if (completing())
      return;
    const std::string name = text_of(first, last);
    std::vector<std::string_view> names;
    for (const attr_info& a : attrs)
      if (belongs(a, tag_name))
        names.push_back(a.name);
    const std::string_view near = macro_kit::closest(name, names);
    const std::string message = "unknown attribute '" + name + "' for <" + std::string(tag_name) + ">";
    if (near.empty())
      (void)mx::__warning(t_[first], message);
    else
      (void)mx::__warning(t_[first], message + "; did you mean '" + std::string(near) + "'?",
                          mx::__replace(t_[first], t_[last], near));
  }

  // ------------------------------------------------------------- end tags ----

  // The end tag at '<' i ('</' name '>'). The innermost open element it
  // closes is the top of open_; elements above one it names are not closed.
  // The name of an end tag that closes an element is linked to the name of
  // its start tag. A void element's end tag, a stray one and a mismatched one
  // link nothing.
  consteval std::size_t end_tag(std::size_t i) {
    bracket(i);
    bracket(i + 1);
    const std::size_t name_at = i + 2;
    if (name_at >= n_) {
      error(t_[i + 1], "expected a tag name");
      return n_;
    }
    if (name_at == cursor_) {
      offer_end(t_[name_at]);
      return skip_tag(name_at + 1);
    }
    if (!macro_kit::is_name(t_[name_at])) {
      error(t_[name_at], "expected a tag name");
      return skip_tag(name_at);
    }
    const std::string_view name = spelling(name_at);
    const bool matches_top = !open_.empty() && open_.back().name == name;
    const tag_info* info = matches_top ? open_.back().info : find_tag(name);
    if (info) {
      role(name_at, mx::__semantic_token_kind::class_);
      refers_to(name_at, info);
    }
    const bool has_close = is_gt(name_at + 1);
    if (has_close)
      bracket(name_at + 1);
    else
      error(t_[name_at], "expected '>' after the end tag name", mx::__insert_after(t_[name_at], ">"));
    const std::size_t last = has_close ? name_at + 1 : name_at;

    if (matches_top) {
      (void)mx::__link(t_[name_at], open_.back().at);
      close_top();
    } else if (info && info->is_void) {
      error(t_[name_at], "void element <" + std::string(name) + "> has no end tag", mx::__remove(t_[i], t_[last]));
    } else if (open_.empty()) {
      error(t_[name_at], "end tag </" + std::string(name) + "> has no open element", mx::__remove(t_[i], t_[last]));
    } else if (std::size_t depth = depth_of(name); depth != open_.size()) {
      // Named further out: the elements above it were not closed.
      while (open_.size() > depth + 1)
        report_and_close_top(t_[i - 1]);
      (void)mx::__link(t_[name_at], open_.back().at);
      close_top();
    } else {
      const open_element top = open_.back();
      error(t_[name_at], "end tag </" + std::string(name) + "> does not match <" + std::string(top.name) + ">",
            mx::__replace(t_[name_at], t_[name_at], top.name));
      note(top.at, "element opened here");
      close_top();
    }
    return last + 1;
  }

  // The index in open_ of the innermost element named name, or its size.
  consteval std::size_t depth_of(std::string_view name) const {
    for (std::size_t k = open_.size(); k-- > 0;)
      if (open_[k].name == name)
        return k;
    return open_.size();
  }

  consteval void close_top() {
    run_ += std::meta::str_lit("</", open_.back().name, ">");
    open_.pop_back();
  }

  // The top element is not closed: reported, with the end tag inserted after
  // `before` (the token before the end tag that closes its parent).
  consteval void report_and_close_top(token before) {
    const open_element top = open_.back();
    error(top.at, "element <" + std::string(top.name) + "> is not closed",
          mx::__insert_after(before, std::define_static_string("</" + std::string(top.name) + ">")));
    close_top();
  }

  // At the end of the input every element still open is not closed.
  consteval void close_unclosed() {
    while (!open_.empty())
      report_and_close_top(t_[n_ - 1]);
  }

  // ------------------------------------------------------------ completion ----

  // Every tag, at the completion token at. When nothing of the start tag
  // follows (no '>', '/' or attribute name), an element with an end tag is
  // inserted with it, as a snippet: the cursor goes into the element ($1),
  // then after the end tag ($0). A void element is its name alone.
  consteval void offer_tags(std::size_t at) const {
    const std::size_t next = at + 1;
    const bool whole = !is_gt(next) && !is_slash(next) && !(next < n_ && macro_kit::is_name(t_[next]));
    for (const tag_info& t : tags) {
      const char* detail = t.is_void ? "void element" : "element";
      if (whole && !t.is_void)
        (void)mx::__complete(t_[at], t.name, std::string(t.name) + ">$1</" + std::string(t.name) + ">$0",
                             mx::__completion_kind::class_, detail, t.doc, true);
      else
        (void)mx::__complete(t_[at], t.name, t.name, mx::__completion_kind::class_, detail, t.doc);
    }
  }

  // The attributes that may be written in a start tag of tag_name.
  consteval void offer_attributes(token at, std::string_view tag_name) const {
    for (const attr_info& a : attrs)
      if (belongs(a, tag_name))
        (void)mx::__complete(at, a.name, a.name, mx::__completion_kind::property,
                             a.tags.empty() ? "global attribute" : "attribute", a.doc);
  }

  // The element an end tag would close: the innermost one open.
  consteval void offer_end(token at) const {
    if (open_.empty())
      return;
    const open_element& top = open_.back();
    (void)mx::__complete(at, top.name, top.name, mx::__completion_kind::class_, "open element",
                         top.info ? top.info->doc : std::string_view());
  }
};

} // namespace detail
} // namespace html_lib

// (A default argument: without one, html!() is refused before the macro runs,
// as "no matching function"; html!() is the empty string.)
__macro html(std::meta::token_sequence ts = ^^{}) {
  namespace mx = std::meta::__x;
  if (ts.empty())
    return ^^{ ::std::string{} };
  html_lib::detail::parser parse(ts);
  parse.parse();
  if (parse.failed() && !parse.completing()) {
    (void)mx::__recover(parse.recovery());
    return ^^{ ::std::string{} };
  }
  return parse.expansion();
}

#endif // HTML_H
