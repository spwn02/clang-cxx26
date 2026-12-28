// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG_MORE -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not=fix-it:
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=page %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_TAG -Rmacro-role -Xclang -code-completion-at=%s:79:23 %s -o - 2>&1 | FileCheck %s --check-prefix=TAG --implicit-check-not='label=href' --implicit-check-not='reported an error' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_ATTR -Rmacro-role -Xclang -code-completion-at=%s:83:26 %s -o - 2>&1 | FileCheck %s --check-prefix=ATTR --implicit-check-not='label=src' --implicit-check-not='reported an error' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_END -Rmacro-role -Xclang -code-completion-at=%s:87:27 %s -o - 2>&1 | FileCheck %s --check-prefix=END --implicit-check-not='label=li' --implicit-check-not='label=div' --implicit-check-not='reported an error' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_HOLE -Rmacro-role -Xclang -code-completion-at=%s:91:29 %s -o - 2>&1 | FileCheck %s --check-prefix=HOLE --implicit-check-not='macro completion' --implicit-check-not='reported an error' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_HALF -Rmacro-role -Xclang -code-completion-at=%s:95:27 %s -o - 2>&1 | FileCheck %s --check-prefix=HALF --implicit-check-not='label=href' --implicit-check-not='reported an error' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_PAREN -Rmacro-role -Xclang -code-completion-at=%s:99:23 %s -o - 2>&1 | FileCheck %s --check-prefix=PAREN --implicit-check-not='label=src' --implicit-check-not='reported an error' --implicit-check-not='error:'
// RUN: %python %S/Inputs/gen_large.py html 300 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// html! (cxx26/examples/macros/include/html.h): diagnostics and their
// fix-its, token roles, the shape of the expansion, completion of tags and
// attributes, and a large input.

#include <html.h>

#include <string>
#include <vector>

std::string name = "Ann";

#if defined(CASE_DIAG)

auto unknown_tag = html!(<lu></lu>); // expected-error {{unknown tag 'lu'; did you mean 'ul'?}}
auto unknown_attr = html!(<a hreff="x"></a>); // expected-warning {{unknown attribute 'hreff' for <a>; did you mean 'href'?}}
auto mismatch = html!(<ul></ol>); // expected-error {{end tag </ol> does not match <ul>}} expected-note {{element opened here}}
auto unclosed_end = html!(<ul><li>"a"</li>); // expected-error {{element <ul> is not closed}}
auto unclosed_mid = html!(<ul><li></ul>); // expected-error {{element <li> is not closed}}
auto no_open = html!(</p>); // expected-error {{end tag </p> has no open element}}
auto void_end = html!(<p><br>"x"</br></p>); // expected-error {{void element <br> has no end tag}}
auto bare_value = html!(<p class=x></p>); // expected-error {{attribute value must be a string literal or { expression }}}
auto duplicate = html!(<p class="a" class="b"></p>); // expected-error {{duplicate attribute 'class'}} expected-note {{first given here}}
auto bare_text = html!(<p>Hello world</p>); // expected-error {{text must be a string literal}}
auto empty = html!(); // no error: the empty string

#elif defined(CASE_DIAG_MORE)

// More shapes of the same errors.
auto far_tag = html!(<zzzzzz></zzzzzz>); // expected-error {{unknown tag 'zzzzzz'}}
auto far_attr = html!(<p zzzzzz="x"></p>); // expected-warning {{unknown attribute 'zzzzzz' for <p>}}
auto wrong_tag_attr = html!(<p src="x"></p>); // expected-warning {{unknown attribute 'src' for <p>}}
auto dashed_ok = html!(<p data-a-b="1" aria-label="L" class="c" for="f"></p>); // expected-warning {{unknown attribute 'for' for <p>}}
auto void_slash_end = html!(<br/></br>); // expected-error {{void element <br> has no end tag}}
auto two_errors = html!(<ul><li></ol>); // expected-error {{end tag </ol> does not match <li>}} expected-note {{element opened here}} expected-error {{element <ul> is not closed}}
auto nested_unclosed = html!(<div><ul><li></div>); // expected-error {{element <li> is not closed}} expected-error {{element <ul> is not closed}}
auto empty_hole = html!(<p>{}</p>); // expected-error {{expected an expression in { }}}
auto keyword_text = html!(<p>if</p>); // expected-error {{text must be a string literal}}
auto number_value = html!(<p class=5></p>); // expected-error {{attribute value must be a string literal or { expression }}}
auto prefixed_text = html!(<p>u8"x"</p>); // expected-error {{text must be a string literal}}
auto no_tag_name = html!(< >); // expected-error {{expected a tag name}}
auto missing_value = html!(<p class=></p>); // expected-error {{attribute value must be a string literal or { expression }}}
#elif defined(CASE_VALID)

std::string page() {
  return html!(<ul class="items"><li>{ name }</li><br/></ul>);
}
std::string form() {
  return html!(<form action="/go"><label for="n">"Name"</label><input type="text" name="n" disabled/></form>);
}
std::string dashed() {
  return html!(<div data-id="7" aria-label="L"></div>);
}
#define ID(x) (x)
std::string wrapped() { return ID(html!(<p class="w">"x"</p>)); }

#elif defined(CASE_FAIL)

// The macro reports an error.
auto failed = html!(<ul class="items"></ol>);

#elif defined(CASE_COMPLETE_TAG)

auto in_tag = html!(<d);

#elif defined(CASE_COMPLETE_ATTR)

auto in_attr = html!(<a h);

#elif defined(CASE_COMPLETE_END)

auto in_end = html!(<ul></);

#elif defined(CASE_COMPLETE_HOLE)

auto in_hole = html!(<p>{ na }</p>);

#elif defined(CASE_COMPLETE_HALF)

auto half = html!(<ul><li );

#elif defined(CASE_COMPLETE_PAREN)

auto paren = html!(<a );

#elif defined(CASE_RECOVER)

// The recovery is do { (void)(h1); ... (void)(hn); do_return ::std::string(); }:
// it parses, so the invocation reports no "in expansion of" note.
std::string recovered = html!(<ul class="a">{ item_count }</ol>); // expected-error {{end tag </ol> does not match <ul>}} expected-note {{element opened here}} expected-error {{use of undeclared identifier 'item_count'}}
// Each hole once, in source order.
std::string two_holes = html!(<p>{ first }<a href={ second }>"x"</b>); // expected-error {{end tag </b> does not match <a>}} expected-note {{element opened here}} expected-error {{element <p> is not closed}} expected-error {{use of undeclared identifier 'first'}} expected-error {{use of undeclared identifier 'second'}}
// An error with no hole recovers do { do_return ::std::string(); }: nothing else is reported.
std::string no_hole = html!(<ul></ol>); // expected-error {{end tag </ol> does not match <ul>}} expected-note {{element opened here}}
// The recovery is a std::string, so a use of it is checked against that type.
auto recovered_member = html!(<ul></ol>).no_such_member; // expected-error {{end tag </ol> does not match <ul>}} expected-note {{element opened here}} expected-error {{no member named 'no_such_member' in 'std::string'}}
// A hole with an error drops only its own statement: the good holes beside it,
// one with a comma inside, are still parsed (the RECAST lines below).
std::string good_and_bad = html!(<ul>{ name }{ zz_missing }{ name.substr(0, 1) }</ol>); // expected-error {{end tag </ol> does not match <ul>}} expected-note {{element opened here}} expected-error {{use of undeclared identifier 'zz_missing'}}
// In a function template the recovery parses at the definition, and the
// instantiation reports nothing more (no consteval-only value).
template <class T> std::string in_template(T t) { return html!(<ul>{ t }{ zz_missing_in_template }</ol>); } // expected-error {{end tag </ol> does not match <ul>}} expected-note {{element opened here}} expected-error {{use of undeclared identifier 'zz_missing_in_template'}}
std::string instantiated = in_template(1);

#elif defined(CASE_LINK)

// The name of an end tag that closes an element is linked to the name of its
// start tag (the use, then the definition), the innermost element first. A
// void element, a mismatched end tag and an element that is not closed link
// nothing (checked over the whole output).
#define ID(x) (x)
std::string linked = html!(<ul><li>"a"</li><br/></ul>);
// LINK: [[# @LINE - 1]]:41:{[[# @LINE - 1]]:41-[[# @LINE - 1]]:43}{[[# @LINE - 1]]:33-[[# @LINE - 1]]:35}: remark: macro link expansion=[[#H1:]]
// LINK: [[# @LINE - 2]]:51:{[[# @LINE - 2]]:51-[[# @LINE - 2]]:53}{[[# @LINE - 2]]:29-[[# @LINE - 2]]:31}: remark: macro link expansion=[[#H1]]
// LINK: remark: macro invocation status=0 expansion=[[#H1]] truncated=0
// Nested elements of one name: each end tag links to its own start tag.
std::string nested = html!(<div><div>"x"</div></div>);
// LINK: [[# @LINE - 1]]:43:{[[# @LINE - 1]]:43-[[# @LINE - 1]]:46}{[[# @LINE - 1]]:34-[[# @LINE - 1]]:37}: remark: macro link expansion=[[#H2:]]
// LINK: [[# @LINE - 2]]:49:{[[# @LINE - 2]]:49-[[# @LINE - 2]]:52}{[[# @LINE - 2]]:29-[[# @LINE - 2]]:32}: remark: macro link expansion=[[#H2]]
// LINK: remark: macro invocation status=0 expansion=[[#H2]] truncated=0
// An end tag named further out: the element above it is reported and not
// linked, the one it closes is (status 1).
std::string outer = html!(<div><p>"x"</div>);
// LINK: [[# @LINE - 1]]:33: error: element <p> is not closed
// LINK: [[# @LINE - 2]]:40:{[[# @LINE - 2]]:40-[[# @LINE - 2]]:43}{[[# @LINE - 2]]:28-[[# @LINE - 2]]:31}: remark: macro link expansion=[[#H3:]]
// LINK: remark: macro invocation status=1 expansion=[[#H3]] truncated=0
std::string mismatch = html!(<ul></ol>);
// LINK: [[# @LINE - 1]]:36: error: end tag </ol> does not match <ul>
// LINK: [[# @LINE - 2]]:24:{{.*}}: remark: macro invocation status=1 expansion=[[#H4:]] truncated=0
std::string single = html!(<div/>);
// LINK: [[# @LINE - 1]]:22:{{.*}}: remark: macro invocation status=0 expansion=[[#H5:]] truncated=0
// An invocation inside a preprocessor macro argument links its own tokens.
std::string wrapped = ID(html!(<p>"x"</p>));
// LINK: [[# @LINE - 1]]:40:{[[# @LINE - 1]]:40-[[# @LINE - 1]]:41}{[[# @LINE - 1]]:33-[[# @LINE - 1]]:34}: remark: macro link expansion=[[#H6:]]
// LINK: remark: macro invocation status=0 expansion=[[#H6]] truncated=0

#endif

// Where the diagnostics are (the text error covers a range).
// WHERE: html.cpp:30:27: error: unknown tag 'lu'; did you mean 'ul'?
// WHERE: html.cpp:31:30: warning: unknown attribute 'hreff' for <a>; did you mean 'href'?
// WHERE: html.cpp:32:29: error: end tag </ol> does not match <ul>
// WHERE: html.cpp:32:24: note: element opened here
// WHERE: html.cpp:33:28: error: element <ul> is not closed
// WHERE: html.cpp:34:32: error: element <li> is not closed
// WHERE: html.cpp:35:24: error: end tag </p> has no open element
// WHERE: html.cpp:36:35: error: void element <br> has no end tag
// WHERE: html.cpp:37:34: error: attribute value must be a string literal or { expression }
// WHERE: html.cpp:38:37: error: duplicate attribute 'class'
// WHERE: html.cpp:38:27: note: first given here
// WHERE: html.cpp:39:27:{39:27-39:38}: error: text must be a string literal

// The fix-its: replace the unknown tag, the unknown attribute, the wrong end tag;
// insert the missing end tag (after the last token, or before the end tag that
// closes its parent); remove the stray, void or duplicate piece; quote a bare
// value or text. The duplicate is removed with the space before it: the
// previous token (the first value) is replaced by itself.
// FIXIT: html.cpp:30:27: error: unknown tag 'lu'; did you mean 'ul'?
// FIXIT: fix-it:"{{.*}}html.cpp":{30:27-30:29}:"ul"
// FIXIT: html.cpp:31:30: warning: unknown attribute 'hreff' for <a>; did you mean 'href'?
// FIXIT: fix-it:"{{.*}}html.cpp":{31:30-31:35}:"href"
// FIXIT: html.cpp:32:29: error: end tag </ol> does not match <ul>
// FIXIT: fix-it:"{{.*}}html.cpp":{32:29-32:31}:"ul"
// FIXIT: html.cpp:33:28: error: element <ul> is not closed
// FIXIT: fix-it:"{{.*}}html.cpp":{33:43-33:43}:"</ul>"
// FIXIT: html.cpp:34:32: error: element <li> is not closed
// FIXIT: fix-it:"{{.*}}html.cpp":{34:35-34:35}:"</li>"
// FIXIT: html.cpp:35:24: error: end tag </p> has no open element
// FIXIT: fix-it:"{{.*}}html.cpp":{35:22-35:26}:""
// FIXIT: html.cpp:36:35: error: void element <br> has no end tag
// FIXIT: fix-it:"{{.*}}html.cpp":{36:33-36:38}:""
// FIXIT: html.cpp:37:34: error: attribute value must be a string literal or { expression }
// FIXIT: fix-it:"{{.*}}html.cpp":{37:34-37:35}:"\"x\""
// FIXIT: html.cpp:38:37: error: duplicate attribute 'class'
// FIXIT: fix-it:"{{.*}}html.cpp":{38:33-38:46}:"\"a\""
// FIXIT: html.cpp:39:27: error: text must be a string literal
// FIXIT: fix-it:"{{.*}}html.cpp":{39:27-39:38}:"\"Hello world\""

// Tag names are class_ (8), attribute names field (6) (a dashed name token by
// token), '<' '>' '/' are bracket (21) and '=' is operator_ (20); text,
// values and holes get none from the macro. Four invocations: a list with a
// hole and a void element, a form, dashed names, and one inside a
// preprocessor macro argument.
// ROLE: html.cpp:61:16: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:17: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:61:20: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:61:25: remark: macro role kind=20 modifiers=0
// ROLE: html.cpp:61:33: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:34: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:35: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:61:37: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:46: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:47: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:48: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:61:50: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:51: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:52: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:61:54: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:55: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:56: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:57: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:61:58: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:61:60: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:16: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:17: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:64:22: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:64:28: remark: macro role kind=20 modifiers=0
// ROLE: html.cpp:64:34: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:35: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:36: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:64:42: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:64:45: remark: macro role kind=20 modifiers=0
// ROLE: html.cpp:64:49: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:56: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:57: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:58: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:64:63: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:64: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:65: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:64:71: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:64:75: remark: macro role kind=20 modifiers=0
// ROLE: html.cpp:64:83: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:64:87: remark: macro role kind=20 modifiers=0
// ROLE: html.cpp:64:92: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:64:100: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:101: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:102: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:103: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:64:104: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:64:108: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:67:16: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:67:17: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:67:21: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:67:25: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:67:26: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:67:28: remark: macro role kind=20 modifiers=0
// ROLE: html.cpp:67:33: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:67:37: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:67:38: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:67:43: remark: macro role kind=20 modifiers=0
// ROLE: html.cpp:67:47: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:67:48: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:67:49: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:67:50: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:67:53: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:70:41: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:70:42: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:70:44: remark: macro role kind=6 modifiers=0
// ROLE: html.cpp:70:49: remark: macro role kind=20 modifiers=0
// ROLE: html.cpp:70:53: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:70:57: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:70:58: remark: macro role kind=21 modifiers=0
// ROLE: html.cpp:70:59: remark: macro role kind=8 modifiers=0
// ROLE: html.cpp:70:60: remark: macro role kind=21 modifiers=0

// The expansion of html!(<ul class="items"><li>{ name }</li><br/></ul>): a do
// expression holding the result string, the fixed markup and the hole
// appended in order, and the string returned. No tag is anchored in the
// expansion (no void cast): each tag name is a token reference (REF below).
// AST: CXXMacroInvocationExpr {{.*}}'::std::string':'std::string'
// AST: DoExpr
// AST: VarDecl {{.*}} html_out_{{[0-9_]+}} '::std::string':'std::string'
// AST-NOT: CStyleCastExpr {{.*}} 'void' <ToVoid>
// AST: StringLiteral {{.*}} "<ul class=\"items\"><li>"
// AST: DeclRefExpr {{.*}} Function {{.*}} 'append_escaped'
// AST: DeclRefExpr {{.*}}html.cpp:61:40> 'std::string' lvalue Var {{.*}} 'name'
// AST: StringLiteral {{.*}} "</li><br></ul>"
// AST-NOT: CStyleCastExpr {{.*}} 'void' <ToVoid>
// AST: DoReturnStmt
// AST: CXXFunctionalCastExpr {{.*}} functional cast to ::std::string
// AST: CXXConstructExpr {{.*}} 'void (std::string &&) noexcept'

// The macro reports an error: the roles it set before it are still reported,
// after the error, so the invocation keeps its colours (the end tag is a tag).
// FAILROLE: html.cpp:75:41: error: end tag </ol> does not match <ul>
// FAILROLE: html.cpp:75:21: remark: macro role kind=21 modifiers=0 expansion=
// FAILROLE: html.cpp:75:22: remark: macro role kind=8 modifiers=0 expansion=
// FAILROLE: html.cpp:75:25: remark: macro role kind=6 modifiers=0 expansion=
// FAILROLE: html.cpp:75:30: remark: macro role kind=20 modifiers=0 expansion=
// FAILROLE: html.cpp:75:38: remark: macro role kind=21 modifiers=0 expansion=
// FAILROLE: html.cpp:75:39: remark: macro role kind=21 modifiers=0 expansion=
// FAILROLE: html.cpp:75:40: remark: macro role kind=21 modifiers=0 expansion=
// FAILROLE: html.cpp:75:41: remark: macro role kind=8 modifiers=0 expansion=
// FAILROLE: html.cpp:75:43: remark: macro role kind=21 modifiers=0 expansion=

// Completing '<d': every tag is a class_ (3) candidate with the doc, and no
// attribute (href is only offered inside a start tag); the unfinished input
// is no error. Nothing of the start tag follows the cursor, so an element
// with an end tag inserts it as a snippet (the cursor in the element, then
// after it); a void element inserts its name alone.
// TAG: remark: macro completion kind=3 label=html insert=html>$1</html>$0 detail=element documentation=The html element: the root of a document. snippet=1
// TAG: remark: macro completion kind=3 label=div insert=div>$1</div>$0 detail=element documentation=The div element: a generic block container. snippet=1
// TAG: remark: macro completion kind=3 label=span insert=span>$1</span>$0 detail=element
// TAG: remark: macro completion kind=3 label=br insert=br detail=void element documentation=The br element: a line break (a void element). snippet=0

// Completing '<a h': the attributes of <a> and the global ones, as properties
// (2), and none that belong to other tags (src is for img).
// ATTR: remark: macro completion kind=2 label=class insert=class detail=global attribute
// ATTR: remark: macro completion kind=2 label=tabindex insert=tabindex detail=global attribute
// ATTR: remark: macro completion kind=2 label=href insert=href detail=attribute documentation=The address of the link.
// ATTR: remark: macro completion kind=2 label=target insert=target detail=attribute

// Completing '</' after '<ul>': the open element.
// END: remark: macro completion kind=3 label=ul insert=ul detail=open element

// Completing inside a hole: the user's tokens are injected, so ordinary C++
// completion offers the variable, and the macro offers nothing of its own.
// HOLE: COMPLETION: name : [#std::string#]name

// A half-typed '<ul><li ' still offers the attributes of <li> (the open
// <ul> and the unfinished tag count as closed) and reports nothing.
// HALF: remark: macro completion kind=2 label=class insert=class detail=global attribute
// HALF: remark: macro completion kind=2 label=id insert=id detail=global attribute

// The cursor right before an auto-paired ')': '<a |)' offers the same.
// PAREN: remark: macro completion kind=2 label=class insert=class detail=global attribute
// PAREN: remark: macro completion kind=2 label=href insert=href detail=attribute
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -ferror-limit=0 -DCASE_RECOVER -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -ferror-limit=0 -DCASE_RECOVER -Xclang -ast-dump -Xclang -ast-dump-filter=good_and_bad %s 2>/dev/null | FileCheck %s --check-prefix=RECAST

// A hole with an error drops only its own statement of the recovery: the
// recovery keeps the type std::string, and the good holes beside the bad one
// (name, and name.substr(0, 1) with its comma) are parsed under it.
// RECAST: VarDecl {{.*}} good_and_bad 'std::string'
// RECAST: RecoveryExpr {{.*}}'std::string' contains-errors
// RECAST-NEXT: CXXBindTemporaryExpr
// RECAST-NEXT: DoExpr {{.*}}'std::string'
// RECAST: DeclRefExpr {{.*}}html.cpp:114:40> 'std::string' lvalue Var {{.*}} 'name'
// RECAST: CXXBindTemporaryExpr {{.*}}html.cpp:114:62, col:78> 'std::string'
// RECAST-NEXT: CXXMemberCallExpr {{.*}} 'std::string'
// RECAST-NEXT: MemberExpr {{.*}} .substr
// RECAST: DeclRefExpr {{.*}}<col:62> 'std::string' lvalue Var {{.*}} 'name'
// RECAST: DoReturnStmt
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=REF --implicit-check-not='remark: macro reference'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=FAILREF --implicit-check-not='remark: macro reference'

// Each known tag name, of a start or an end tag, refers to its documented
// object in html_lib::tag, and each known attribute name to its object in
// html_lib::attr (a keyword takes a trailing '_': class_, for_); the macro
// does not rename them through the markup. A dashed attribute (data-id,
// aria-label) has no object and no reference; nothing else of the markup has
// one either (checked over the whole output).
// REF: html.cpp:61:17:{61:17-61:19}: remark: macro reference entity='html_lib::tag::ul' rename=0 expansion=
// REF: html.cpp:61:20:{61:20-61:25}: remark: macro reference entity='html_lib::attr::class_' rename=0 expansion=
// REF: html.cpp:61:35:{61:35-61:37}: remark: macro reference entity='html_lib::tag::li' rename=0 expansion=
// REF: html.cpp:61:48:{61:48-61:50}: remark: macro reference entity='html_lib::tag::li' rename=0 expansion=
// REF: html.cpp:61:52:{61:52-61:54}: remark: macro reference entity='html_lib::tag::br' rename=0 expansion=
// REF: html.cpp:61:58:{61:58-61:60}: remark: macro reference entity='html_lib::tag::ul' rename=0 expansion=
// REF: html.cpp:64:17:{64:17-64:21}: remark: macro reference entity='html_lib::tag::form' rename=0 expansion=
// REF: html.cpp:64:22:{64:22-64:28}: remark: macro reference entity='html_lib::attr::action' rename=0 expansion=
// REF: html.cpp:64:36:{64:36-64:41}: remark: macro reference entity='html_lib::tag::label' rename=0 expansion=
// REF: html.cpp:64:42:{64:42-64:45}: remark: macro reference entity='html_lib::attr::for_' rename=0 expansion=
// REF: html.cpp:64:58:{64:58-64:63}: remark: macro reference entity='html_lib::tag::label' rename=0 expansion=
// REF: html.cpp:64:65:{64:65-64:70}: remark: macro reference entity='html_lib::tag::input' rename=0 expansion=
// REF: html.cpp:64:71:{64:71-64:75}: remark: macro reference entity='html_lib::attr::type' rename=0 expansion=
// REF: html.cpp:64:83:{64:83-64:87}: remark: macro reference entity='html_lib::attr::name' rename=0 expansion=
// REF: html.cpp:64:92:{64:92-64:100}: remark: macro reference entity='html_lib::attr::disabled' rename=0 expansion=
// REF: html.cpp:64:104:{64:104-64:108}: remark: macro reference entity='html_lib::tag::form' rename=0 expansion=
// REF: html.cpp:67:17:{67:17-67:20}: remark: macro reference entity='html_lib::tag::div' rename=0 expansion=
// REF: html.cpp:67:50:{67:50-67:53}: remark: macro reference entity='html_lib::tag::div' rename=0 expansion=
// REF: html.cpp:70:42:{70:42-70:43}: remark: macro reference entity='html_lib::tag::p' rename=0 expansion=
// REF: html.cpp:70:44:{70:44-70:49}: remark: macro reference entity='html_lib::attr::class_' rename=0 expansion=
// REF: html.cpp:70:59:{70:59-70:60}: remark: macro reference entity='html_lib::tag::p' rename=0 expansion=

// A failed invocation keeps its references (status 1): the start tag, its
// attribute and the mismatched end tag, which is a known tag too.
// FAILREF: html.cpp:75:41: error: end tag </ol> does not match <ul>
// FAILREF: html.cpp:75:22:{75:22-75:24}: remark: macro reference entity='html_lib::tag::ul' rename=0 expansion=
// FAILREF: html.cpp:75:25:{75:25-75:30}: remark: macro reference entity='html_lib::attr::class_' rename=0 expansion=
// FAILREF: html.cpp:75:41:{75:41-75:43}: remark: macro reference entity='html_lib::tag::ol' rename=0 expansion=
// FAILREF: html.cpp:75:15:{{.*}}: remark: macro invocation status=1 expansion=
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -ferror-limit=0 -DCASE_LINK -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=LINK --implicit-check-not='remark: macro link'
