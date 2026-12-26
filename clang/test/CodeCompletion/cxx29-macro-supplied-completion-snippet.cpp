// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -Rmacro-role -Xclang -code-completion-at=%s:51:11 %s -o - 2>&1 | FileCheck %s --implicit-check-not='label=broken'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -Rmacro-role -Xclang -code-completion-at=%s:52:14 %s -o - 2>&1 | FileCheck %s --check-prefix=GRAMMAR --implicit-check-not='label=broken'

#include <__meta/token_locations.h>

namespace mx = std::meta::__x;

// With __snippet, the insert text is an LSP snippet without variables; text
// that is not one records nothing.
__macro snip(std::meta::token_sequence raw) {
  for (std::meta::token t : raw)
    if (mx::__is_completion(t)) {
      (void)mx::__complete(t, "frac", "frac{$1}{$2}",
                           mx::__completion_kind::keyword, {}, {}, true);
      (void)mx::__complete(t, "plain", "plain");
      (void)mx::__complete(t, "broken", "bad${", mx::__completion_kind::text,
                           {}, {}, true);
    }
  return ^^{ };
}

// The grammar, as clangd's snippetToPlainText reads it.
__macro grammar(std::meta::token_sequence raw) {
  constexpr auto text = mx::__completion_kind::text;
  for (std::meta::token t : raw)
    if (mx::__is_completion(t)) {
      (void)mx::__complete(t, "ok_placeholders", "${1:x} + ${2:y}", text, {},
                           {}, true);
      (void)mx::__complete(t, "ok_choice", "${1|a\\,b,c|}", text, {}, {}, true);
      (void)mx::__complete(t, "ok_nested", "${1:outer ${2:inner}}", text, {},
                           {}, true);
      (void)mx::__complete(t, "ok_escapes", "\\$1 a\\}b \\\\", text, {}, {},
                           true);
      (void)mx::__complete(t, "ok_final", "x$0", text, {}, {}, true);
      (void)mx::__complete(t, "ok_brace", "a}b{c", text, {}, {}, true);
      (void)mx::__complete(t, "ok_backslash", "\\frac{${1}}\\", text, {}, {},
                           true);
      (void)mx::__complete(t, "broken_open", "${1", text, {}, {}, true);
      (void)mx::__complete(t, "broken_variable", "$x", text, {}, {}, true);
      (void)mx::__complete(t, "broken_placeholder", "${1:a", text, {}, {},
                           true);
      (void)mx::__complete(t, "broken_dollar", "a$", text, {}, {}, true);
      (void)mx::__complete(t, "broken_choice", "${1|a|b}", text, {}, {}, true);
      // Not a snippet: the same text is recorded as it is.
      (void)mx::__complete(t, "ok_literal", "${1", text, {}, {}, false);
    }
  return ^^{ };
}

void test() {
  snip!(fr);
  grammar!(ok);
}

// CHECK: remark: macro completion kind=6 label=frac insert=frac{$1}{$2} detail= documentation= snippet=1
// CHECK: remark: macro completion kind=0 label=plain insert=plain detail= documentation= snippet=0

// GRAMMAR: remark: macro completion kind=0 label=ok_placeholders insert=${1:x} + ${2:y} detail= documentation= snippet=1
// GRAMMAR: remark: macro completion kind=0 label=ok_choice insert=${1|a\,b,c|} detail= documentation= snippet=1
// GRAMMAR: remark: macro completion kind=0 label=ok_nested insert=${1:outer ${2:inner}} detail= documentation= snippet=1
// GRAMMAR: remark: macro completion kind=0 label=ok_escapes insert=\$1 a\}b \\ detail= documentation= snippet=1
// GRAMMAR: remark: macro completion kind=0 label=ok_final insert=x$0 detail= documentation= snippet=1
// GRAMMAR: remark: macro completion kind=0 label=ok_brace insert=a}b{c detail= documentation= snippet=1
// GRAMMAR: remark: macro completion kind=0 label=ok_backslash insert=\frac{${1}}\ detail= documentation= snippet=1
// GRAMMAR: remark: macro completion kind=0 label=ok_literal insert=${1 detail= documentation= snippet=0
