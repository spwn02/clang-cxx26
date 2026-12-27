# Expression-macro examples

Twelve example macros (user code, P4380 `__macro` / `name!(...)`) and the
shared helper header `include/macro_kit.h`. C++29 only; the fork's clang and
libc++ are required.

## Building

    cmake -S cxx26/examples/macros -B build-examples -G Ninja \
          -DCMAKE_CXX_COMPILER=$HOME/.local/opt/clang-cxx29-local/bin/clang++
    nice ninja -C build-examples -j6
    ctest --test-dir build-examples

Lyra (command-line parsing) is fetched at a pinned commit; nothing third-party
is committed.

The example headers `regex.h` and `sql.h` share their names with POSIX `<regex.h>` and
unixODBC `<sql.h>`. With `-I cxx26/examples/macros/include`, `#include <regex.h>` and
`#include <sql.h>` find the examples instead, in every header of the translation unit.

## Examples

| Macro | Modelled on | Produces | Demo command | Limits |
| --- | --- | --- | --- | --- |
| `bitflags!` | Rust `bitflags!` | a flag-set struct with `\| & ^ ~`, `contains`, constants and a `std::formatter` (`bitflags.h`) | `demo_bitflags` | errors are `static_assert` text; namespace scope only |
| `qty!` | `mp-units` / `std::chrono` literals | a `units::quantity<units::dim<L,M,T>>` whose value is computed in SI by the macro, with unit hover and completion, a note at the suggested unit's declaration (`qty.h`) | `demo_qty` | `3km` needs a space; a leading sign is refused (`qty!(-9.81 m/s^2)`: expected a number) |
| `json!` | Rust `serde_json::json!` | a typed value from JSON-like tokens: a struct per object, `std::array`/`std::tuple` per array, C++ expressions as values, and `json_lib::dump` back to text by reflection (`json.h`) | `demo_json` | no navigation to a key (K5/K6); about 330 keys exhaust the step limit (#580); commas in template arguments split a value (#568); a nested `json!` or a lambda in a value fails (the value is spliced twice) |
| `html!` | Rust `maud!` / JSX | a `std::string` from HTML written as tokens: fixed markup escaped and folded while the macro runs, `{ expr }` holes escaped when they run, tag and attribute completion (an element with an end tag inserts both tags as a snippet), hover on tags and attributes, located errors with fix-its (`html.h`) | `demo_html` | end tag not linked to its start tag (K4) |
| `format!` / `println!` | Rust `format!` / `println!` | one `std::format` / `std::println` call from a format string whose braces name variables, member paths, positional or named arguments, each evaluated once; unmatched braces and unused arguments are located errors with fix-its (`format.h`) | `demo_format` | no navigation or completion inside the string (K5-K7); errors point at the whole string; arguments are not parsed after an error (no recovery) |
| `tex!` | LaTeX math / Julia `Symbolics` | a `double` expression from a TeX formula (`\frac`, `\sqrt`, `^`, subscripts, Greek letters, implicit multiplication): a sub-tree without variables is folded into one exact literal, a variable is the user's own token, with command completion (`\frac` and `\sqrt` insert their brace groups as a snippet), hover texts (a command's documentation; the formula and its constant parts in Unicode, with their values) and located errors with fix-its (`tex.h`) | `demo_tex` | split letters not navigable (K5/K6); `\u`, `\U`, `\N` commands draw `-Wunicode`; a generated 200-term formula needs about 729k of the default 1,048,576 constant-evaluation steps, so very large formulas may need `-fconstexpr-steps` |
| `sql!` | Rust `sqlx::query!` / C# LINQ | a typed query from a SELECT written as tokens, checked against the structs of a namespace: `row` is the tuple of the selected member types, `run` filters and sorts a span of rows, `to_string` prints the SQL; `{expr}` parameters, completion of columns, tables and keywords, hover and rename through each table and column token, a note at the member's declaration for a type mismatch, located errors with fix-its (`sql.h`) | `demo_sql` | a query stops at its first error, so renaming a table or column refuses while a query names it after an error; arguments are not parsed after an error (no recovery); no ambiguous-column error (one table per query); alias not linked (K4); very slow in clangd for large queries |
| `regex!` | CTRE / Rust `lazy-regex` | a matcher written as C++ for a pattern string (ECMAScript subset with named groups and `\k<name>`): `match` and `search` return an optional struct made for the invocation, with `whole` and a `std::string_view` per named group; backtracking, constant-evaluable, nothing of the pattern read at run time; located errors with a fix-it for a misspelt group name (`regex.h`) | `demo_regex` | errors and fix-its cover the whole pattern (K5); `\k<name>` not linked (K4); no completion inside the pattern (K7) |
| `grammar!` | PEG.js / Rust `pest` / Boost.Spirit | a parser written as C++ for a PEG (`/` choice, `* + ?`, `"literals"`, `['a'-'z']` classes, rule references): a struct per rule (`value` follows the expression: tuple, variant, vector, optional, `std::unique_ptr` for a cycle; `text` is what it matched) and a `parse_<rule>` function, the rule names the user's own tokens; located errors for an undefined rule (with a fix-it), a duplicate, a missing `=` and left recursion, a warning for an unused rule, completion of rule names (`grammar.h`) | `demo_grammar` | renaming a rule does not rename names made from it (`parse_<rule>`, #573); 60 rules cost +4.4 s of compile time (#577) |
| `args!` | Rust `clap` derive / Lyra | a command line written as tokens (`-v --verbose "help"; -n --count <N: int> = 3 "help"; <input: std::string> "help"`): an `options` struct (members from the long flags, `-` as `_`, the types and defaults the user's own C++), `parse(argc, argv)` over a Lyra parser that throws `std::runtime_error` with Lyra's message, and `help()`; located errors for a duplicate flag, a flag with no long name, a missing help string (with a fix-it) and a malformed entry, completion of the type (`args.h`; links Lyra, run cases in `args_test`) | `demo_args` | dashed members have no source position (no navigation at a dashed flag name) |
| `tr!` | Rust `fluent` / `gettext` macros | a message looked up by its key in a catalog while the program compiles, `tr!<messages>(cart.items, count = 3)` becomes one `std::format` call with the `{name}` placeholders numbered and each argument evaluated once; an unknown key (with a did-you-mean fix-it), a missing argument (with a fix-it), a duplicate argument and a malformed placeholder are located errors, an unused argument a warning with a fix-it; completion of key segments with the message text as documentation, the message text as the hover of a key (`tr.h`) | `demo_tr` | arguments are not parsed after an error (no recovery); a key segment cannot start with a digit |
| `closure!` | Rust closures | a lambda from `closure!(|x| x > 1)`: `|a, b|` or `||` parameters (`auto&&`, `name: Type` in Rust's order, or a C++ declaration), an expression or block body, an optional `-> Type`, `[&]` captures by default (`[]` where a lambda cannot have a capture-default, such as namespace scope, class scope, a default argument or a template argument: `closure!` asks `std::meta::__x::__lambda_may_capture()`, which answers for the point of the invocation, true in a function, lambda or consteval block body and in a default member initializer), `move` for `[=] mutable` and a written `[p = std::move(p)]` list; a malformed closure is a located error and expands to a lambda of any arity so the code after it keeps compiling; no error is reported while the editor completes inside the body (`closure.h`) | `demo_closure` | a typed parameter whose type has a top-level comma is split there |

`demo/hello_kit.cpp` is the smoke test of `macro_kit`.

## After an error

`html!`, `json!`, `tex!`, `bitflags!`, `grammar!` and `args!` call `mx::__recover`, only on a path that reports
`mx::__error` and never while completing. Clang then parses the recovery in place of the failed expansion, so the code
after the invocation keeps its names and the real errors inside it are reported.

- `html!` recovers `do { (void)(hole); ... do_return ::std::string(); }`, `tex!`
  `do { (void)(var); ... do_return 0.0; }` and `json!` `do { (void)(value); ... }`, which is `void` and has no fixed
  type. Each hole, variable or value is a statement of its own, so one with an error drops only itself: in a comma
  expression, an operand with an error would drop the whole recovery.
- `bitflags!`, `grammar!` and `args!` recover the declarations of the entries without an error. A duplicate keeps its
  first definition. An entry that names a dropped entry in its value, type or default is dropped too, transitively.
  A grammar rule that did not parse becomes a stub, and a reference to an undefined rule becomes a `std::monostate`
  member.
- `sql!`, `format!`, `tr!`, `qty!` and `regex!` supply no recovery.

## Known limits

The examples are user code written against the API as it is today. Each limit
below is one the examples ran into. K items are the planned API changes
(K1-K11). A number such as #580 is the issue that tracks a limit with no K item.

### Limits of today's API

K items and their tracking issues: K1, K2 and K11 were #558 (done in slice 1); K3, K8, K9 and K10 were #559 (done in
slice 2); K4 is #560; K5, K6 are #561; K7 is #562.

- K3, by design: renaming a support entity (`html_lib::tag::ul`, `units::km`) never edits markup, and find-references
  from it no longer lists markup in other files. The tokens are K3 references without `rename_through`, not anchors,
  and clangd knows K3 references only in the file being edited.
- K4: no link between two tokens of the invocation. `<ul></ul>`: the end tag is not linked
  to its start tag; `\k<year>` is not linked to `(?<year>`; `AS u` is not linked to `u.name`.
- K5/K6: a made name has the location of the header, not of the user's token. `json!({"port": 1}).port`
  goes to `json.h`; `4ac` in `tex!` gives `a` and `c` with no C++ hover (the hover shows only the formula's text);
  `{name}` in `format!` has no hover or rename.
  `regex!` group members and a dashed `args!` flag (`--dry-run`) have the same limit.
  Errors cannot point inside a string literal: `regex!("(ab")` and a `format!` brace error mark the whole string.
- K7: no completion inside a string literal. `format!("{na|}")`: the macro never runs.
  `regex!(R"((?<year>a)\k<ye|)")`: the macro runs on a literal without its closing `)"`.
- No K item: an error stops the parse of the arguments of macros that supply no recovery. `sql!`, `format!` and
  `tr!` do not parse their `{expr}` or argument expressions after an error, so those are not highlighted or hovered
  until the error is fixed. `qty!` and `regex!` supply none either.
- No K item: a recovery is used for expression, declaration and statement invocations only. A declaration or
  statement invocation expanded at template instantiation (`std::meta::expand_at_instantiation()`), and a member,
  operator or mem-initializer invocation, do not recover.
- No K item: no example uses the role kinds `decorator` and `event`; they are tested generically.
- No K item: `std::meta::id` with an integer argument, while the macro holds a container, records a stray
  "allocation ... not deallocated" note. The note is shown after a located error and can replace the real reason a
  macro failed. `bitflags!` and `grammar!` build names with `macro_kit::digits` instead (#588).
- No K item: a macro cannot emit declarations outside its scope (`queue_injection` is refused),
  so `bitflags!` uses one constrained partial specialization of `std::formatter` (#578).
- No K item: a splice does not group. `\(v) == x` mis-parses for `v` = `a | b`; `bitflags!` works around it (#583).
- No K item: fix-its are token-anchored. There is no "insert before token" and no whitespace-aware remove
  (`html!` duplicate attribute rewrites `"a" class="b"` as `"a"`; `sql!` inserts ` FROM` after `name`) (#575).
- No K item: generated tokens point at the header. A flag named `bits` is reported inside `bitflags.h`
  with "expanded from macro" (#576).
- No K item: an empty invocation is refused before the macro runs. `bitflags!()` needs `ts = ^^{}` as default (#574).
- No K item: running out of constexpr steps is silent. `json!` with about 330 keys and `html!` built with
  `std::string` fail with "did not produce a token sequence" and no mention of `-fconstexpr-steps` (#580).
- No K item: a macro-time floating-point overflow has no message (`qty!(1e308 km)`).
- No K item: a computed value has no source tokens, so it is not a hover or go-to target (`qty!`, `tex!` folded constants) (#576).
  `tex!` shows its values in hover texts instead.
- No K item: the macro name prints its reflection argument as `^^(namespace)`:
  `expression macro 'sql<^^(namespace)>' reported an error` (#584).

### clangd bugs

- Go-to-definition, hover and rename work at a class, namespace or field name that a declaration macro makes at
  namespace or class scope, at its token inside the invocation (`mk_struct!(aa);`, `grammar!` rule names, `args!`
  flag names). They still find nothing at the names made by a declaration macro in statement position (inside a
  function); by a declaration macro invoked from another declaration macro (`outer!(cc)` expanding to
  `mk_struct!(\(name));`); through a `#define` wrapping a declaration-macro invocation; and by a deferred invocation
  in a class template (`template <class T> struct Tpl { mk_struct!(ee); };`). These are tracked in the gaps plan
  (#594).
- No completion for a token injected inside a local struct member declaration (`json!` works around it by
  declaring an alias first). `o1!(cert_pa)`: clangd returns 0 items, clang returns `cert_path` (#569).
- Completion right after `name!(...)` offers namespace-scope items where `f(...)` offers none (#572).
- Cost on large inputs, measured with `cxx26/dev/macro-examples/measure-clangd.sh`
  (`clangd --check`; every figure is a delta over the same file with the invocations replaced by a string):
  `sql!` with 100 WHERE comparisons costs +148 s (151 s against 3.5 s), while plain clang takes 2.7 s for
  the file. In an earlier run the cost grew superlinearly (+0.3 s at 10 comparisons, +4.3 s at 50).
  The cause (#571): three of clangd's default clang-tidy checks, `readability-misleading-indentation`,
  `bugprone-unused-raii` and `bugprone-unused-return-value`, take time exponential in the nesting depth of a
  braced initializer, and the result of `sql!` is a deeply nested aggregate. With ClangTidy removed in `.clangd`
  the same file takes 3.91 s, and a hand-written nested aggregate at depth 22 takes 18 s in `bugprone-unused-raii`
  alone. Workaround, in `.clangd`:

      Diagnostics:
        ClangTidy:
          Remove: [readability-misleading-indentation, bugprone-unused-raii, bugprone-unused-return-value]

  `grammar!` with 60 rules costs +4.4 s, which is the macro's own compile cost, not clangd's: plain clang takes
  6.90 s on the same file, clangd 7.17 s with tidy and 7.31 s without, and a time trace puts it in template
  instantiation of the generated parser, with 0.29 s of constexpr work in the macro (#577).
  Every other example stays under +0.7 s at its large-input size.

### Lexing traps

- `=>`, `>=`, `>>` arrive as one token. `html!(<p class=></p>)` and `args!` (`<N: int>= 3`,
  `<v: std::vector<int>>`) split them in the macro.
- A number runs into following letters. `qty!(3km)` is one pp-number and reports `expected a number`;
  `tex!(4ac)` is split by the macro; `--utf-8` arrives as `utf` `-` `8`.
- `.404` is one pp-number, so `tr!<messages>(error.404)` reports `expected a key segment`.
- `<:` is a digraph. `args!` `<: int>` (name omitted) gets the compiler's `expected ']'`.
- `\u`, `\U`, `\N` start a universal-character-name. `tex!` `\upsilon`, `\Upsilon`, `\Nu` draw `-Wunicode` before
  the macro runs (#585).
- Lowercase `and`, `or`, `not` arrive as `&&`, `||`, `!`; `sql!` matches keywords by spelling.
- Unbalanced braces are the compiler's error before the macro runs: `tex!(\sqrt{2)`.
- A comma inside template arguments splits a value or argument (`json!`, `format!`, `tr!`).
  `std::pair<int, int>{}` needs parentheses (#568).

### Per-example limits

- `bitflags!`: errors are `static_assert` text, with no did-you-mean or fix-it (`big = 1 << 9` on `std::uint8_t`; #576).
  Declaration macros are namespace scope only (a local class cannot define friends or static members).
- `qty!`: `3km` needs a space (see lexing).
- `json!`: a missing comma is not told from an expression. In `{"a": 1 "b": 2}` the value reads as `1 "b": 2` (#568).
- `html!`: a nested `html!` in a hole is escaped like any value. Only 16 attributes per start tag are checked for duplicates.
- `format!` / `println!`: `{u.v}` with a named argument `u` is refused (it would evaluate `u` twice).
  Prefixed literals (`L"..."`, `u8"..."`) are refused. libc++ constexpr `std::format` fails when the output
  reaches 256 characters and there is an argument, so the large test stays below that (#579).
- `tex!`: a variable is one letter (`ab` is `a*b`). `tex!()` needs a default argument to reach the macro.
- `sql!`: the macro's name prints its reflection argument as `^^(namespace)` (see above, #584); lowercase `and`/`or`/`not` are matched by spelling.
- `regex!`: a repeat of a group recurses once per iteration, so constant evaluation stops at a few hundred
  iterations (`-fconstexpr-depth`). `(a*)+` on `aa` gives group 1 = `aa` (ECMAScript), libc++'s `std::regex` an empty group.
  The header `regex.h` shadows POSIX `<regex.h>` (see Building).
- `grammar!`: renaming a rule leaves the `calc::parse_<rule>` callers behind (#573). `parse_<rule>` is a function
  template, so `&calc::parse_expr` needs `<>`. By-value chains deeper than about 120 hit the template depth limit of 1024.
  Libc++ containers cost about 100 constexpr steps per operation, so the macro uses small raw arrays.
  The completion parse drops the grammar (no visible effect).
- `args!`: with a positional argument, Lyra takes `--bogus` as its value (`{"prog", "--bogus"}` parses).
  Colliding member names (`--dry-run` and `--dry_run`) are left to clang's redeclaration error, located in the header.
- `tr!`: the result is a run-time `std::string`, not a constant. `tr!<messages>()` reports through
  `std::constexpr_error_str` with its notes. A comma inside `<>` in an argument splits it (see lexing, #568).
