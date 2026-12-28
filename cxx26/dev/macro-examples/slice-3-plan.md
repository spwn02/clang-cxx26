# Macro example suite, slice 3 - Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the macro API its "DSL-local names" addition, K4 `__link(token use, token def)`.
- A DSL-local definition and its uses inside one invocation get go-to-definition, document highlight and in-invocation rename.
- When the definition token is also the declaration of a C++ entity, renaming that entity also edits the linked uses (the "join").

Then `html!` links each end tag to its start tag, and `sql!` links each alias use to `AS u`.

**Architecture:**
- **Records.** K4 travels as slice 2's `macro link` remark: two char ranges (use, then definition) and the expansion id. The constant evaluator buffers it in slice 2's record buffer, and Sema re-emits it with the expansion id on the paths that deliver roles.
- **clangd.** `StoreDiags` collects link remarks. `MacroRecordTable` builds link groups (the use-to-definition graph inside one invocation) and their agreement. `locateSymbolAt`, `findDocumentHighlights` and `rename` consult links before slice 2's K3 branch.
- **Rename.** A group without a C++ declaration at its definition renames as a DSL-local name, inside its invocation, under slice 2's invocation rule. A group whose definition is renamed as a C++ entity takes its uses along.
- No `.td` change, no `Sema.h` change, no new semantic-token type or modifier.

**Tech Stack:**
- Language and API: C++29 fork (`-std=c++29`, P4380 expression macros, P2996 reflection), `<__meta/token_locations.h>` (`std::meta::__x`).
- Compiler: the constant evaluator (`ExprConstantMeta.cpp`) and Sema (`SemaExpr.cpp`).
- clangd: Diagnostics, MacroRecords, XRefs, Rename.
- Tests: clang lit + FileCheck, libc++ lit, ClangdTests, the clangd replay harness, `cxx26/dev/nvim-check`.

**Spec:** `cxx26/dev/macro-examples/macro-examples-design.md`:
- the "API additions" row K4, and the precedence paragraph after the table ("go-to-definition, document highlight and rename use the K4 link if there is one (an end tag goes to its start tag; renaming a tag renames the pair), else the K3 entity");
- the rename-refusal paragraph after it;
- "Non-goals" (LSP linked editing), "Evidence per slice";
- the `html!` and `sql!` example sections.

Slice 2's plan (`slice-2-plan.md`) holds unless restated here. This plan consumes its names exactly as written there; Task 1 Step 1 checks them against what landed.

**Issues:**
- #560, slice 3 (this plan); epic #565; the gaps-plan issue #594.
- Folded gaps: none.
- Gaps found go to #560 as comments.

Execution: subagent-driven (owner's choice for slice 1)

Amended after slice 2 (drift check 2026-12-27): see the slice-3 ledger's preflight report.

## Global Constraints

- **Scratch.** `T` = the executor's job scratch directory (never inside the repo). Scratch files, probes and logs go under `$T/...`.
- **C++29 only.** Tests are `-std=c++29`. libc++ tests under `libcxx/test/libcxx/meta/` carry their own `UNSUPPORTED: c++03, ..., c++26` line.
- **New name.** There is one: `std::meta::__x::__link`.
  - It is declared only in `<__meta/token_locations.h>`. Nothing is exported by `<meta>` or `import std;`.
  - The allowlist gains `extension-name std::meta::__x::__link` (`libcxx/utils/vocabulary_allowlist.txt`, after `__hover`).
- **Metafunction id** (position-indexed, never reordered): append `__metafn_macro_link` after `__metafn_macro_hover` in `libcxx/include/__meta/metafunction_ids.h`. Append the table entry `{ Metafunction::MFRK_bool, 2, 2, macro_link }` after `macro_hover`'s at the end of `Metafunctions[]` in `clang/lib/AST/ExprConstantMeta.cpp`.
- **Remark** (consumed from slice 2, not added): `remark_macro_link`, text `macro link expansion=%0`, group `MacroRecord` (`-Rmacro-record`).
  - Source ranges: the use, then the definition, each a char range of one token.
  - The remark's location is the begin of the use.
  - If the drift check finds the ID missing, add it in Task 1 exactly as slice 2's Global Constraints table gives it, and say so in the commit message. Adding it rebuilds most of clang.
- **Cap:** 4096 links per evaluation (slice 2's `trimMacroRecords`; the evaluator keeps 4097). Overflow sets `truncated=1` on the invocation record.
- **Delivery** follows K2 and slice 2:
  - links are emitted on success (status 0), and after located errors when the body returned (status 1);
  - with status 2 nothing is emitted except the invocation record;
  - the invocation record stays the last diagnostic of an expansion.
- **Precedence** (slice 3 completes slice 2's rule):
  - go-to-definition, document highlight and rename: K4 link, then K3 entity, then the AST;
  - hover, find-references, semantic highlighting and `getDeclAtPositionWithRelations`: unchanged by K4.
  - K4 adds no range to `findReferences`. The K4 branches of `locateSymbolAt` and `findDocumentHighlights` serve display callers only (ClangdServer.cpp:1100, :1115, :1147; Check.cpp:446, :452).
  - Task 4's alias K3 records reach `findReferences` only through slice 2's `IncludeMacroRecords` gate (XRefs.cpp:1694, :1833): ClangdServer passes `true`, ScopifyEnum keeps the default `false`.
- **Legend unchanged.** No new semantic-token type or modifier.
- **Valid programs keep their meaning.** `__link` changes no code generation. A program that does not call it compiles exactly as before.
- **Pending Sema.h edits:** carried unchanged from slice 2 (no slice-3 task touches `clang/include/clang/Sema/Sema.h`).
- **Builds and disk.**
  - Build with `nice ninja -C build-llvm -j6 <targets>` at most; use `-j4` when `free -g` shows under 16 GiB available.
  - Never start a build while a lit run uses the compiler. Never run two lit runs on one build at once.
  - Wipe `build-libcxx/libcxx/test/__config_cache__` before every libc++ lit run.
  - Prune `Output/` dirs after the gate, and check free disk space (`df -h .`) before a full build.
- **Background work.** Run long commands with `run_in_background` and wait on the PID or on a `DONE` marker the command writes. Never `pgrep -f`/`pkill -f`. Arm a watchdog on every background job.
- **Lit scope.** A task that touches an example header or the record transport runs the whole `clang/test/Reflection/macro-examples` directory, not only the file it edited.
- **Replay evidence.** For every replay run, report `grep -c '^done '`, which must equal the number of scenarios run, and an empty `grep FAIL`.
- **Commits.** One per task. Styles:
  - `[clang] ...`, `[clangd] ...`, `[libc++] ...`, `[examples] ...`, `[docs] ...`;
  - no `Co-Authored-By` or Claude trailers (owner rule).

  Do not push before Task 5 Step 7's conditions hold (the owner's slice-2 decision).
- **GitHub.** Always `gh ... -R spwn02/clang-cxx26`. No private project names in issue text. Closing #560 needs advisor validation (Task 5).
- **Tests.**
  - Red first: every step that adds behaviour first runs its new test and shows it fail.
  - Exact values: remark text, `{L:C-L:C}{L:C-L:C}` from `-fdiagnostics-print-source-range-info` (both ranges; text alone is vacuous), LSP fields, refusal reasons.
  - Every `never-contain` replay line sits on a step with a matching `must-contain`.
  - Every `CHECK-NOT` is bounded by positive checks, or backed by `--implicit-check-not`.
  - No refusal test is flipped to success. If a change makes an existing refusal test pass as a rename, stop and report it.
  - A test that pinned a gap is flipped, never deleted.
- **The link record kind gets these tests:**
  - two expansions of one invocation that disagree, one of them failed (Task 1 lit, Task 2 `MacroRecords.LinksDisagree`);
  - a PCH and a module variant (Task 1);
  - a pin that records from the preamble are lost (Task 2).
- **Commands used throughout:**
  - clang lit: `build-llvm/bin/llvm-lit -sv <paths>`
  - libc++: `nice ninja -C build-libcxx -j6 cxx-test-depends` when `libcxx/include` changed, then `rm -rf build-libcxx/libcxx/test/__config_cache__ && libcxx/utils/libcxx-lit build-libcxx -sv --param std=c++29 <paths>`.
  - ClangdTests: `nice ninja -C build-llvm -j6 ClangdTests && build-llvm/tools/clang/tools/extra/clangd/unittests/ClangdTests --gtest_filter='<filter>'`
  - clangd lit: `build-llvm/bin/llvm-lit -sv clang-tools-extra/clangd/test`
  - replay: `bash cxx26/dev/clangd-replay/run-all.sh "$PWD/build-llvm/bin/clangd" > $T/replay.out 2>&1; grep -c '^done ' $T/replay.out; grep FAIL $T/replay.out`. Its exit code is unreliable.
  - examples build: `nice ninja -C build-examples -j6 && ctest --test-dir build-examples --output-on-failure`
  - Neovim: `cxx26/dev/nvim-check/run.sh FILE OUT`, then grep `OUT` (format in `cxx26/dev/nvim-check/README.md`).
  - Replay coordinates in this plan are the 1-based line:column of the token. `steps.json` takes 1-based lines and 0-based columns (column minus 1). The output prints `N results | L:C | ...` for definition and highlight and `N edits | L:C | ...` for rename, all 1-based.
  - The standard probe flags: `-std=c++29 -nostdinc++ -isystem libcxx/include -idirafter build-libcxx/include/c++/v1 -I cxx26/examples/macros/include -fsyntax-only`.

## Deviations from the design and the meta-plan

Planning on 2026-12-14 settled these. An executor reading the spec follows the plan:

- **No linked-editing tests.** The design's Evidence list names "linked editing" among the clangd unit tests; its Non-goals exclude `textDocument/linkedEditingRange`. The non-goal wins.
- **`\k<year>` waits for slice 4.** A backreference inside a string needs K5 positions. This slice tests the join with a generic declaration-macro member instead (a `VarDecl`; a `FieldDecl` too once #570 has landed). Task 5 adds the `\k<name>` item to #561.
- **`format!` named argument to its use (design section 2, "K4") also waits for slice 4.** It needs K5, and the meta-plan's slice-4 sketch does not list it. Task 5 adds it to #561.
- **K4 does not change hover, find-references, semantic highlighting or `getDeclAtPositionWithRelations`.** The design's precedence paragraph names K4 only for go-to-definition, document highlight and rename. Cost: find-references at an alias lists the table's references (through its K3 record), not the alias group.
- **`sql!` alias tokens also get K3, to the table, without `rename_through`.** Not in the design.
  - Before this slice, hover and definition at an alias token answer nothing (replay 2026-12-28 at 441c97364b8c, before Task 4: definition at `u` in `u.name` gives 0 results, hover gives none). The alias has a role record but no reference or hover record.
  - With the K3 record, hover at an alias shows `struct users`, definition at `AS u` goes to the table, and the alias tokens are a real K4+K3 case in an example.
  - Keywords (`SELECT`, `AS`, ...) keep the wrong answer. That gap belongs to the gaps plan (#594, Task 11b); this slice neither fixes nor documents it.
  - Two consequences, both accepted:
    - through slice 2's `refsTo`, find-references and document highlight at `struct users` or at a table token also list every alias token. Pinned by Task 4's replay step `highlight-table`;
    - rename at an alias with no linked use (`SELECT name FROM users AS u`) has no group, so slice 2's rule 1 refuses with `the macro does not rename 'shop::users' through this token`. That is safe, though the wording names the table.
- **Disagreement includes absence.** A use that one delivered expansion links and another does not is a disagreement (Task 2). The meta-plan only says "disagreeing records yield nothing".
- **A link counts only inside its own invocation.** The compiler records any two tokens with file positions. A token of a `^^{...}` quote in the macro's own body has one (probe 2026-12-14: `__role` on such a token records at the macro definition's line). clangd keeps a link only when both ends lie in the extent of the invocation record of the same expansion.

OWNER QUESTION: none.

## Review Focus

1. **A status-1 invocation with an unlinked token spelled like the group.** A group rename refuses with that token's location. It never leaves the token stale.
   - Task 3: `RenameTest.MacroLinkLocatedErrorRefusesUnlinkedToken`.
   - Task 4: replay `example-sql` `rename-broken-alias`.
2. **A C++ entity spelled like a DSL name.** Renaming the C++ entity neither edits nor refuses the linked DSL tokens, even in a status-1 invocation. A group rename never edits the C++ entity.
   - Task 3: `RenameTest.MacroLinkSameSpelledEntity`.
3. **Nested pairs with one name** (`<div><div></div></div>`). Groups are keyed by the definition's extent, not by spelling, so a rename edits only its own pair.
   - Task 3: `RenameTest.MacroLinkNestedPairs`.
   - Task 4: replay `example-html` `rename-nested-inner`.
4. **An entity rename that would split a group.** An edit lands on a linked use whose definition is not renamed. The rename refuses; it never renames half a group.
   - Task 3: `RenameTest.MacroLinkUseOnlyRefuses`.
5. **Link ends outside the invocation.** A definition token from a quote in the macro's body, or an invocation written in a `#define` body, gives the compiler a link record. clangd drops it: no definition or highlight goes to the macro's source.
   - Task 1: lit `body_link` and `PAIR` cases.
   - Task 2: `MacroRecords.LinkOutsideInvocationDropped`.

---

## File structure

```
libcxx/include/__meta/metafunction_ids.h           __metafn_macro_link (Task 1)
libcxx/include/__meta/token_locations.h            __link (Task 1)
libcxx/utils/vocabulary_allowlist.txt              __link (Task 1)
clang/lib/AST/ExprConstantMeta.cpp                 macro_link + table entry (Task 1)
clang/lib/Sema/SemaExpr.cpp                        link re-emission: `EmitRecords(MacroRecordKind::Link)` on both paths (Task 1)
clang/test/Reflection/expression-macro-link.cpp    NEW (Task 1)
clang/test/PCH/macro-records.cpp + Inputs/macro-records.h              extended (Task 1)
clang/test/Modules/macro-records.cppm + Inputs/macro-records-use.cpp   extended (Task 1)
libcxx/test/libcxx/meta/token_links.pass.cpp, token_links.verify.cpp   NEW (Task 1)
clang-tools-extra/clangd/Diagnostics.{h,cpp}       MacroRecordRemark::Kind::Link, DefExtent, link collector (Task 2)
clang-tools-extra/clangd/MacroRecords.{h,cpp}      links, link, linkGroup, linksDisagree, isLinkDefinition (T2); unprovenOccurrences (T3)
clang-tools-extra/clangd/XRefs.cpp                 K4 in locateSymbolAt, findDocumentHighlights (Task 2)
clang-tools-extra/clangd/refactor/Rename.{h,cpp}   linkedDeclaration (Task 2); K4 in rename(), renameMacroLinkGroup, joinMacroLinks (Task 3)
clang-tools-extra/clangd/unittests/{MacroRecordsTests,XRefsTests,RenameTests}.cpp   (Tasks 2, 3)
cxx26/examples/macros/include/{html,sql}.h         Task 4
clang/test/Reflection/macro-examples/{html,sql}.cpp                    Task 4
cxx26/dev/clangd-replay/scenarios/{example-html,example-sql}/{t.cpp,steps.json,expect}   Task 4
clang/docs/LanguageExtensions.rst, cxx26/examples/macros/README.md  Task 5
```

`expression-macro-link.cpp` copies the RUN prefix of `expression-macro-roles-on-failure.cpp` (written `<prefix>` below): `%clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions`.

Its header:

```cpp
#include <__meta/token_locations.h>
#include <debugging>
#include <meta>
using std::meta::token_sequence;
namespace mx = std::meta::__x;
```

Columns in this plan are computed from the exact line texts given. If a line's text changes, recompute every column on it. Line numbers in CHECK lines use `[[# @LINE - k]]`.

ClangdTests code uses `withReflectionOperator` (`@@` for `^^`) and `useRealLibcxx(TU)`, as slice 2's `MacroRecordsTests.cpp` does. The shared macros:

```cpp
namespace lib { int target = 1; }
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
__macro lnk_err(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); (void)mx::__error(ts[0], "bad"); return @@{ 0 }; }
__macro lnk_ref(token_sequence ts) {
  (void)mx::__refers_to(ts[0], @@lib::target); (void)mx::__refers_to(ts[1], @@lib::target);
  (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
__macro chain(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); (void)mx::__link(ts[2], ts[1]); return @@{ 0 }; }
__macro nest(token_sequence ts) { (void)mx::__link(ts[2], ts[1]); (void)mx::__link(ts[3], ts[0]); return @@{ 0 }; }
__macro vars(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ int \(ts[0]) = 1; }; }
```

The `dep_link`/`pick_link` code is Task 1's (with `@@` for `^^`). A test whose code reports an error (`lnk_err`, `dep_link`) marks that line `// error-ok`, as slice 2's tests do.

---

### Task 1: Drift check, then K4 `__link` in the compiler

**Files:**
- Modify:
  - `libcxx/include/__meta/metafunction_ids.h` (append `__metafn_macro_link`);
  - `libcxx/include/__meta/token_locations.h` (after `__hover`);
  - `libcxx/utils/vocabulary_allowlist.txt`.
- Modify: `clang/lib/AST/ExprConstantMeta.cpp`:
  - new `macro_link`;
  - table entry after `macro_hover`'s.
- Modify `clang/lib/Sema/SemaExpr.cpp`: add `EmitRecords(MacroRecordKind::Link);` after `EmitRecords(MacroRecordKind::Hover);` on both paths (:8954 and :9001). Links then come after hovers and before completion candidates. The invocation record (scope_exit) stays last.
  - SemaExpr.cpp has peer WIP (hunks at 21820-24440 at check time). Commit only your own hunk, index-only (`git apply --cached` of your own diff), and check that `git diff --cached` shows only it (ledger L316: a peer once swept a fixer's hunk).
- Create:
  - `clang/test/Reflection/expression-macro-link.cpp`;
  - `libcxx/test/libcxx/meta/token_links.pass.cpp`, `libcxx/test/libcxx/meta/token_links.verify.cpp`.
- Extend: `clang/test/PCH/macro-records.cpp` + `Inputs/macro-records.h`; `clang/test/Modules/macro-records.cppm` + `Inputs/macro-records-use.cpp`.

**Interfaces:**
- Consumes (slice 2, Task 1, in `clang/include/clang/AST/Metafunction.h`):

  ```cpp
  enum class MacroRecordKind { None, Role, Completion, Invocation, Reference, Hover, Link };
  MacroRecordKind getMacroRecordKind(unsigned DiagID);
  bool isExpressionMacroRecordDiag(unsigned DiagID);
  std::optional<CharSourceRange> mapRecordRange(const SourceManager &SM,
                                                const LangOptions &LangOpts,
                                                SourceLocation First,
                                                SourceLocation Last);
  ```

  Also consumed:
  - `diag::remark_macro_link`;
  - the `EvalInfo` buffer `MacroRecordDiagnostics` and `MacroRecordCounts[7]` (Link limit 4097);
  - the `Diagnoser`'s in-body / speculative / outside-body routing (outside a body: `err_macro_located_outside_body`).
- Consumes (slice 2, Task 2, static in `SemaExpr.cpp`):

  ```cpp
  static bool trimMacroRecords(SmallVectorImpl<PartialDiagnosticAt> &Diags);
  static void emitMacroInvocationRecord(Sema &S, Expr *Fn, SourceLocation RParenLoc,
                                        MacroInvocationStatus Status, uint64_t Expansion, bool Truncated);
  /// Emits a record remark without Sema's instantiation-context printing.
  static void emitMacroRecordRemark(Sema &S, SourceLocation Loc,
                                    const PartialDiagnostic &PD);
  ```

  Also consumed: the per-call `MacroRoleExpansionID`.
- Produces (`token_locations.h`, `std::meta::__x`):

  ```cpp
  // The token __use is a use of the DSL-local name that the token __def
  // defines. Returns false, recording nothing, when either token has no file
  // position (a macro body, scratch space) or both are the same token.
  consteval bool __link(token __use, token __def);
  ```

  It passes `(__use, __def)` to `__metafunction(__detail::__metafn_macro_link, ...)`.
- Produces (`ExprConstantMeta.cpp`): `static bool macro_link(...)`, with the metafunction signature of `macro_token_role`.
- Produces (observable): `remark: macro link expansion=<E>` with the ranges `{use}{def}`, delivered as roles are.

- [ ] **Step 1: Drift check.** Read slice 2's landed code, its ledger `.superpowers/sdd/slice-2-plan/progress.md` (every `Ruling:` line) and `final-review-report.md`. For each item below, record "as planned" or the difference. A difference amends this plan's Consumes blocks and the dependent steps before Step 2. List the amendments in the Task 1 commit message; Task 5 repeats them in #560.
  1. `remark_macro_link` in `DiagnosticSemaKinds.td`: text `macro link expansion=%0`, `InGroup<MacroRecord>`. If it is missing, add it (Global Constraints).
  2. `Metafunction.h`: the names and signatures above. `ExprConstant.cpp`: the Link limit 4097. `trimMacroRecords` caps links at 4096.
  3. **Re-emission.** Per kind, not generic. In `Sema::EvaluateMacroExpansion`, the `EmitRecords` lambda (SemaExpr.cpp:8898-8905) is called for Role, Reference and Hover only: on the located-error path (:8952-8954) and on the success path (:8999-9001). A link remark stays in the buffer and is never emitted, so links need the Sema change of Step 4: add `EmitRecords(MacroRecordKind::Link);` beside them on both paths (it copies the `PartialDiagnostic`, streams `MacroRoleExpansionID` into the copy and calls `emitMacroRecordRemark`). Never `Diag(PD.first, PD.second)`: that brings back the misplaced "in instantiation of" note. Links come after hovers and before completion candidates. The CHECK lines below assume only that the invocation record comes after them.
  4. `metafunction_ids.h` ends with `__metafn_macro_hover`. `Metafunctions[]` ends with the `macro_hover` row.
  5. clangd, slice 2 Task 3:
     - `MacroRecordRemark` fields;
     - `StoreDiags::HandleDiagnostic`: link remarks return without collecting;
     - `MacroRecordTable` members (`contains`, `entity`, `referencesDisagree`, `refsTo`, `hoverTexts`, `invocations`, `invocationAt`, `unprovenOccurrences`) and `macroInvocationExtents`;
     - `Invocation` has `std::vector<unsigned> Expansions` (one id per entry of `Statuses`; Task 2 consumes it);
     - which offsets `entity(Loc)` accepts at a token's end (at HEAD `entity`, `referencesDisagree` and `referenceAt` take `[B, E)` only; `referenceTouching(Loc, TB)` is the token-based rule).
  6. Slice 2 Tasks 5 and 6:
     - the K3 branches in `locateSymbolAt` and `findDocumentHighlights`;
     - `macroRenameError` and its message;
     - the K3 check in `rename()` and its position before `spelledIdentifierTouching`;
     - the reasons of rule 3 (`the invocation did not expand`, `the invocation's expansions disagree`, `the invocation reported an error and the token has no record`, `the invocation's records were truncated`, `the invocation is in another file`);
     - the tail of `rename()` after `RenameDecl` is chosen is not factored (inline, Rename.cpp:1910-2010). Task 3 adds a K4 arm and no helper.
  7. Item 7: decide by a probe at BASE. Rename `xx` from `rec{}.xx` in `fields!(rec xx ;)` with `int r = rec{}.xx;` (without `__link`). If the macro's `xx` token is not edited, `MacroLinkJoinsField` is `DISABLED_`. (`RenameTest.DeclMacroRawArgument` has no `FieldDecl` case, so the test cannot answer it.)
  8. `html.h`:
     - `start_tag` and `end_tag` record `__refers_to` per tag name (no `rename_through`), `void` element tags included;
     - the anchors are gone;
     - `open_element::at` is the start tag's name token.
  9. `sql.h`:
     - `find_table` and `resolve` record `__refers_to(..., true)`;
     - `check_qualifier`'s unaliased branch records `__refers_to(t_[q], table_.type, true)` (slice 2 adds it for ledger R7). If it does not, stop and report: it is slice 2's fix, not this slice's.
  10. Replay:
      - `example-html` lines 16-17 and the steps `rename-tag` (a refusal at `br`, 4:70; 4:20 unpinned) and `hover-end-tag`;
      - `example-sql` line 14 and the steps `rename-age` (5 edits) and `rename-table` (an edit count, or a refusal: record which).
  11. `clang/test/PCH/macro-records.cpp`, `clang/test/Modules/macro-records.cppm` and `MacroRecords.PreambleRecordsLost` exist, with one `#ifdef CASE_<KIND>` section and one RUN per case.
- [ ] **Step 2: Write the failing tests.** `expression-macro-link.cpp` has four RUN lines:

  ```
  // RUN: %clang <prefix> -Xclang -verify %s
  // RUN: not %clang <prefix> -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro link'
  // RUN: not %clang <prefix> %s 2>&1 | FileCheck %s --check-prefix=OFF --implicit-check-not='remark:'
  // RUN: %clang <prefix> -DTRUNC -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=TRUNC --implicit-check-not='remark: macro link'
  ```

  The code, in this order. Everything except the `TRUNC` case sits under `#else`.

  ```cpp
  #define ID(x) (x)
  #define BODY_TOK body
  #define PAIR(a, b) lnk!(a b)

  #ifdef TRUNC
  __macro many_links(token_sequence ts) { for (int i = 0; i != 4097; ++i) (void)mx::__link(ts[1], ts[0]); return ^^{ 0 }; }
  int big = many_links!(def use);
  // TRUNC-COUNT-4096: [[# @LINE - 1]]:27: remark: macro link expansion=[[#]]
  // TRUNC: remark: macro invocation status=0 expansion=[[#]] truncated=1
  #else
  __macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return ^^{ 0 }; }
  int l1 = lnk!(def use);
  // CHECK: [[# @LINE - 1]]:19:{[[# @LINE - 1]]:19-[[# @LINE - 1]]:22}{[[# @LINE - 1]]:15-[[# @LINE - 1]]:18}: remark: macro link expansion=[[#L1:]] [-Rmacro-record]
  // CHECK: remark: macro invocation status=0 expansion=[[#L1]] truncated=0
  int l2 = ID(lnk!(def use));
  // CHECK: [[# @LINE - 1]]:22:{[[# @LINE - 1]]:22-[[# @LINE - 1]]:25}{[[# @LINE - 1]]:18-[[# @LINE - 1]]:21}: remark: macro link
  ```

  Then these cases, each with its exact CHECK lines:
  - **Delivery at status 1:**
    - `__macro lnk_err(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); (void)mx::__error(ts[0], "link reported"); return ^^{ 0 }; }`
    - `int l3 = lnk_err!(def use); // expected-error {{link reported}}`
    - `CHECK: error: link reported`
    - `CHECK: [[# @LINE - 2]]:23:{[[# @LINE - 2]]:23-[[# @LINE - 2]]:26}{[[# @LINE - 2]]:19-[[# @LINE - 2]]:22}: remark: macro link expansion=[[#L3:]]`
    - `CHECK: remark: macro invocation status=1 expansion=[[#L3]]`
    - `OFF: error: link reported`
  - **Nothing at status 2:** `lnk_noreturn` copies `no_return` of `expression-macro-roles-on-failure.cpp`, with `(void)mx::__link(ts[1], ts[0]);` first and the message `no return`. `int l4 = lnk_noreturn!(def use); // expected-error {{no return}}` gives `CHECK: error: no return`, then `CHECK: [[# @LINE - 2]]:10:{{.*}}: remark: macro invocation status=2` (and no link remark: `--implicit-check-not`).
  - **Return values.** `__macro link_result(token_sequence ts) { return mx::__link(ts[1], ts[0]) ? ^^{ 1 } : ^^{ 0 }; }`:
    - `static_assert(link_result!(a a) == 1);` with `CHECK: [[# @LINE - 1]]:30:{[[# @LINE - 1]]:30-[[# @LINE - 1]]:31}{[[# @LINE - 1]]:28-[[# @LINE - 1]]:29}: remark: macro link`;
    - `static_assert(link_result!(BODY_TOK a) == 0);` (a token from a macro body; no remark);
    - `__macro self_link(token_sequence ts) { return mx::__link(ts[0], ts[0]) ? ^^{ 1 } : ^^{ 0 }; }` with `static_assert(self_link!(a) == 0);` (no remark).
  - **A definition in the macro's own body** (Review Focus 5). The compiler records it; clangd drops it (Task 2). The macro line, with the invocation on the next line:
    - `__macro body_link(token_sequence ts) { constexpr auto q = ^^{ zz }; return mx::__link(ts[0], q[0]) ? ^^{ 1 } : ^^{ 0 }; }`
    - `static_assert(body_link!(a) == 1);`
    - `CHECK: [[# @LINE - 1]]:26:{[[# @LINE - 1]]:26-[[# @LINE - 1]]:27}{[[# @LINE - 2]]:63-[[# @LINE - 2]]:65}: remark: macro link`
  - **An invocation in a `#define` body** (Review Focus 5). Each end maps to its own argument's spelling, but the invocation has no record (its extent is in the macro body):
    - `int l5 = PAIR(def, use);`
    - `CHECK: [[# @LINE - 1]]:20:{[[# @LINE - 1]]:20-[[# @LINE - 1]]:23}{[[# @LINE - 1]]:15-[[# @LINE - 1]]:18}: remark: macro link`
    - `CHECK-NOT: remark: macro invocation`, bounded by the deferred `status=3` CHECK of the `dep_link` case (the outside-body case between them has no CHECK and evaluates no macro).
  - **Outside a body** (errors only; probe 2026-12-14 with `__role`: the error is reported at the header line):
    - `constexpr auto q2 = ^^{ zz yy };`
    - `static_assert(mx::__link(q2[1], q2[0])); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{in call to}}`
    - `// expected-error@* {{located macro diagnostics are only valid in an expression-macro body}}`
  - **Two expansions disagree, one failed** (last in the file: instantiation remarks print at the end of the translation unit). The probe 2026-12-14 confirmed the columns and that the two instantiations take consecutive expansion ids.

    ```cpp
    __macro dep_link(int n, token_sequence ts) {
      (void)std::meta::expand_at_instantiation();
      const bool two = std::meta::is_constant_expression(n) && std::meta::extract<int>(std::meta::constant_of(n)) == 2;
      (void)mx::__link(ts[2], two ? ts[1] : ts[0]);
      if (two)
        (void)mx::__error(ts[0], "two refused");
      return ^^{ 1 };
    }
    template <int N> int pick_link() { return dep_link!(N, a b a); } // expected-error {{two refused}}
    // CHECK: [[# @LINE - 1]]:43:{{.*}}: remark: macro invocation status=3 expansion=[[#D:]]
    int p1 = pick_link<1>();
    int p2 = pick_link<2>(); // expected-note {{in instantiation of function template specialization 'pick_link<2>' requested here}}
    // CHECK: [[# @LINE - 4]]:60:{[[# @LINE - 4]]:60-[[# @LINE - 4]]:61}{[[# @LINE - 4]]:56-[[# @LINE - 4]]:57}: remark: macro link expansion=[[#D + 1]]
    // CHECK: remark: macro invocation status=0 expansion=[[#D + 1]]
    // CHECK: error: two refused
    // CHECK: [[# @LINE - 7]]:60:{[[# @LINE - 7]]:60-[[# @LINE - 7]]:61}{[[# @LINE - 7]]:58-[[# @LINE - 7]]:59}: remark: macro link expansion=[[#D + 2]]
    // CHECK: remark: macro invocation status=1 expansion=[[#D + 2]]
    #endif
    ```

  libc++ tests:
  - `token_links.pass.cpp`: defines `#define BODY_TOK body`, `link_result`, `self_link` and `body_link` as above, and holds the three `static_assert`s of the return-value case and `body_link`'s.
  - `token_links.verify.cpp`: the outside-body case.

  PCH and module variants:
  - `Inputs/macro-records.h`: `__macro linked(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return ^^{ 1 }; }`
  - `macro-records.cppm`: `export __macro linked(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return ^^{ 1 }; }`
  - Each RUN is a copy of its file's `CASE_REFERENCE` RUN, with `-DCASE_LINK --check-prefix=LINK` (it keeps `--implicit-check-not='remark: macro'`).
  - The section (the use file is the same, with the prefix `macro-records-use.cpp:`):

    ```
    #ifdef CASE_LINK
    int r = linked!(a a);
    // LINK: macro-records.cpp:[[# @LINE - 1]]:19:{[[# @LINE - 1]]:19-[[# @LINE - 1]]:20}{[[# @LINE - 1]]:17-[[# @LINE - 1]]:18}: remark: macro link expansion=1
    // LINK: macro-records.cpp:[[# @LINE - 2]]:9:{[[# @LINE - 2]]:9-[[# @LINE - 2]]:21}: remark: macro invocation status=0 expansion=1 truncated=0
    #endif
    ```
- [ ] **Step 3: Build libc++ test deps and clang; run the tests and see them fail** (no `__link`).
- [ ] **Step 4: Implement.**
  - **`macro_link`** is forward-declared after `macro_hover`'s (:1022) and defined after `macro_hover`'s.
  - It reads each argument with `getSingleToken(Evaluator, Args[I], Tok)`. `!getSingleToken(...) || !Tok` is API misuse and fails the evaluation (`return true`), as in `readTokenEnds`.
  - Each token maps with `mapRecordRange(C.getSourceManager(), C.getLangOpts(), Tok->getLocation(), Tok->getLocation())`.
  - If either mapping refuses, or the two begins are equal: `return SetAndSucceed(Result, makeBool(C, false));`.
  - Otherwise: `PartialDiagnostic &PD = Diagnoser(UseRange->getBegin(), diag::remark_macro_link); PD << *UseRange << *DefRange; return SetAndSucceed(Result, makeBool(C, true));`.
  - It checks neither spelling nor invocation membership. clangd does (Task 2).
  - Sema: `EmitRecords(MacroRecordKind::Link);` after `EmitRecords(MacroRecordKind::Hover);` on both paths (:8954 and :9001). Links then come after hovers and before completion candidates. The invocation record (scope_exit) stays last. Commit only your own hunk, index-only (`git apply --cached` of your own diff), and check that `git diff --cached` shows only it.
- [ ] **Step 5: Run.**
  - `llvm-lit -sv clang/test/Reflection clang/test/PCH clang/test/Modules/macro-records.cppm clang/test/CodeCompletion`;
  - libc++ `libcxx/test/libcxx/meta libcxx/test/std/experimental/token-injection`.
- [ ] **Step 6: Commit** `[clang] K4: __link records a DSL-local definition and its use as a macro link remark`. The libc++ header and test changes ride in this commit, as in slices 1 and 2. List the drift-check amendments in the message body.

### Task 2: Link table, go-to-definition and document highlight

**Files:**
- Modify:
  - `clang-tools-extra/clangd/Diagnostics.h`, `Diagnostics.cpp` (`macroRecordRemark` and `StoreDiags::HandleDiagnostic`: the link case);
  - `MacroRecords.h`, `MacroRecords.cpp` (`build` and the new members);
  - `XRefs.cpp` (`locateSymbolAt`, `findDocumentHighlights`: a K4 branch before slice 2's K3 branch);
  - `refactor/Rename.h`, `refactor/Rename.cpp` (`linkedDeclaration`).
- Test: `MacroRecordsTests.cpp`, `XRefsTests.cpp`.

**Interfaces:**
- Consumes (slice 2, Task 3): `MacroRecordRemark`, `StoreDiags::setMacroRecordCollector`, `MacroRecordTable` with `Extent`, `Invocation`, `build`, `entity`, `referencesDisagree`, `referenceTouching`, `referenceAt`, `refsTo`, `references`, `extentRange`, `invocations`, `invocationAt`; `ParsedAST::getMacroRecordTable()`. From Task 1: the link remark.
- Consumes (slice 2, Task 5): the K3 branches of `locateSymbolAt` and `findDocumentHighlights`.
- Produces (`Diagnostics.h`):

  ```cpp
  struct MacroRecordRemark {
    enum class Kind { Invocation, Reference, Hover, Link };
    // ... slice 2's fields ...
    CharSourceRange DefExtent;          // Link: the second range (the definition)
  };
  ```

- Produces (`MacroRecords.h`, `MacroRecordTable`):

  ```cpp
  struct Link { Extent Use; Extent Def; };
  /// Every agreeing link (deduplicated across expansions), by Use.Begin.
  llvm::ArrayRef<Link> links() const;
  /// The definition of the agreeing link whose use covers Loc (half-open
  /// [B, E), as referenceAt). std::nullopt at a token that is only a
  /// definition, at an unlinked token, and in a disagreeing group.
  std::optional<Extent> link(SourceLocation Loc, const SourceManager &SM) const;
  /// Every member (definitions and uses) of the agreeing group covering Loc,
  /// in file order; empty when none, or when the group disagrees.
  llvm::SmallVector<Extent, 4> linkGroup(SourceLocation Loc, const SourceManager &SM) const;
  /// True when Loc covers a member of a group that has a disagreeing use.
  bool linksDisagree(SourceLocation Loc, const SourceManager &SM) const;
  /// True when Loc covers the definition of an agreeing link.
  bool isLinkDefinition(SourceLocation Loc, const SourceManager &SM) const;
  /// The cursor variants, one per member above, with the same names and the
  /// result types above, taking `const syntax::TokenBuffer &TB` in place of
  /// `SM`. They try the spelled token on the cursor's right, then the one on
  /// its left, as referenceTouching does; the first token a member covers
  /// decides. With no token touching the cursor, Loc itself.
  ```

  Consumed from slice 2: `MacroRecordTable::Invocation::Expansions` (`std::vector<unsigned>`, one expansion id per entry of `Statuses`). Rule 1 below finds a link's invocation through it.
- Produces (`refactor/Rename.h`, free function): `linkedDeclaration` is defined in Rename.cpp, outside the anonymous namespace, and declared in `refactor/Rename.h`. It reuses `locateDeclAt` and `renameThroughRefusal` as they are (no copies). XRefs.cpp and the tests include `refactor/Rename.h`; all three files are in clangDaemon (CMakeLists.txt:64, :104, :120, :152). MacroRecords.h needs no `ParsedAST` forward declaration.

  ```cpp
  /// The C++ declaration a link definition token names, in this order:
  /// - the entity of an agreeing single-token K3 reference at Def with
  ///   rename_through and the entity's spelling (recordedToken and
  ///   renameThroughRefusal, Rename.cpp:754-785);
  /// - nullptr when a K3 reference without rename_through, or disagreeing
  ///   K3 records, are at Def ("K3 beats an anchor");
  /// - else a NamedDecl from SelectionTree + targetDecl at Def (locateDeclAt,
  ///   Rename.cpp:168-188) whose nameLocation's spelling begins at Def;
  /// - else nullptr.
  const NamedDecl *linkedDeclaration(ParsedAST &AST, SourceLocation Def);
  ```

- **`build`'s link rules** (the algorithm, which the signatures do not fix):
  1. **Keep.** A link remark is kept only when both ends are in the main file and the invocation record with the same expansion id has an extent containing both ends. All others are dropped (Review Focus 5).
  2. **Agreement.** For each kept use extent `U` of invocation `I`:
     - collect, per expansion of `I` whose status is `MIS_Expanded` or `MIS_LocatedError`, the definition extents recorded for `U`;
     - `U` agrees when every such expansion recorded exactly one distinct definition for `U` (identical records in one expansion count once: `many_links` sends 4096) and all are equal;
     - a use linked to two definitions in one expansion, linked to different definitions in two expansions, or linked in one delivered expansion and absent from another, disagrees. This mirrors K3: a single conflicting expansion gives nothing; roles' last-wins is not used.
  3. **Groups.** Connected components of the undirected use-definition graph over every kept link. A group with a disagreeing use is disagreeing as a whole, which also covers its definitions.
  4. **Touching.** The members are half-open like `referenceAt`: `Loc` covers extent `[B, E)` when `B <= O < E`. The cursor variants (the `TokenBuffer` overloads) mirror `referenceTouching`: the right token first, then the left. Callers keep "K4, then K3". Slice 2's `entity` is unchanged.
     - Boundary note: at a boundary, a left-hand member's link beats a right-hand token's K3 record (K4 is asked first). Nothing pins this, and no example hits it. A later example that does may want the other order.
- **Precedence** (this task's half). The K4 branches call the cursor variants:
  - **`locateSymbolAt`.** First, `linksDisagree` gives `{}`, with no fall-through.
    - At a use (`link(Loc)` has a value): one `LocatedSymbol`, with `Name` the definition's spelling, `PreferredDeclaration` and `Definition` at the definition's range, and no `ID`.
    - At a definition that is no use: slice 2's K3 branch; else, when `linkedDeclaration` is non-null, the existing AST path; else one `LocatedSymbol` at the definition itself. SelectionTree never guesses at a definition.
  - **`findDocumentHighlights`.** `linksDisagree` gives `{}`. A non-empty `linkGroup` gives one `DocumentHighlight` of kind `Text` per member.
    - When `linkedDeclaration` of the group's root is non-null, add the highlights the existing path computes for that declaration's name.
    - The other way round, the existing K3/AST result gains the members (kind `Text`) of every agreeing group whose root it highlights. So the same set comes back from a linked use and from a C++ use.
    - Deduplicate by range. The declaration path's kind wins.
  - **Root.** A group's root is a member that is a definition and no use. With several, the first in file order. A cycle has none, so it never joins.

- [ ] **Step 1: Write the failing tests.**
  - **`MacroRecords.LinkTable`:** `int a = lnk!($def[[d]] $use[[u]]);`
    - `links()` holds one `Link` whose `Use` and `Def` equal the annotated offsets;
    - `link(Loc, SM)` at `use`'s begin returns `def`'s extent, and at its end offset gives `std::nullopt`;
    - the `TokenBuffer` variant at `use`'s end offset returns `def`'s extent;
    - `link` at `def` returns `std::nullopt`;
    - `isLinkDefinition` is true at `def` and false at `use`;
    - `linkGroup` at either is `{def, use}`;
    - `linkGroup` at `a` is empty.
  - **`MacroRecords.LinkChainIsOneGroup`:** `chain!($a[[a]] $b[[b]] $c[[c]])` gives:
    - `linkGroup` at `c` equal to `{a, b, c}`;
    - `link` at `c` is `b`, and at `b` is `a`;
    - `isLinkDefinition` true at `a` and at `b`.
  - **`MacroRecords.LinksDisagree`:** the `dep_link`/`pick_link` code. At the use (column 60) and at both definitions (56, 58):
    - `linksDisagree` is true;
    - `link` is `std::nullopt` and `linkGroup` is empty.

    `links()` is empty.
  - **`MacroRecords.LinkAbsentInOneExpansionDisagrees`:** the same code, but with `N == 2` reporting `__error(ts[0], ...)` without calling `__link`. `linksDisagree` is true at the use.
  - **`MacroRecords.LinkOutsideInvocationDropped`:** `body_link!(a)` and `int p = PAIR(d, u);` (Task 1's macros). Add `int k = lnk!($kd[[d]] $ku[[u]]);`. `links()` holds exactly that link (`Use` = `ku`, `Def` = `kd`), and none from `body_link!(a)` or `PAIR(d, u)`. `linksDisagree` is false at `a`, `d` and `u`.
  - **`MacroRecords.PreambleRecordsLost`:** extend slice 2's test.
    - In `inc.h`, after the `hh` line, add `__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }` and `int hl = lnk!($ha[[a]] $hb[[b]]);`. `ASSERT_LT` its end against the main file's size, as for `hh`; lengthen the main file's comment if needed.
    - In the main file, after `int n`, add `int ml = $mli[[lnk!($mlc[[c]] $mld[[d]])]];`.
    - Expect `Invocations.size() == 4u`, with `Invocations[3].Range == Shifted("mli")`.
    - Expect `links()` to hold exactly one link: `Use == Shifted("mld")`, `Def == Shifted("mlc")`.
    - At the main-file location of offset `offsets(Header, "hb").first`, `link` gives no value.
  - **`TokenSequenceNavigation.MacroLinkDefinition`:** `int a = lnk!($def[[name]] na^me);`. One result, `Name == "name"`, `PreferredDeclaration.range == Code.range("def")`, and `Definition->range` equal.
  - **`TokenSequenceNavigation.MacroLinkDefinitionAtDefinition`:** `lnk!(na^me name)` gives one result at the cursor token itself.
  - **`TokenSequenceNavigation.MacroLinkDefinitionAtTokenEnd`:** `lnk!($def[[name]] name^)` gives `def`.
  - **`TokenSequenceNavigation.MacroLinkThroughPPArgument`:** `#define ID(x) (x)` with `int b = ID(lnk!($def[[name]] na^me));` gives `def`.
  - **`TokenSequenceNavigation.MacroLinkHighlights`:** at either token of `lnk!([[name]] [[name]])`, `findDocumentHighlights` equals `highlightsFrom` of the two plain ranges (kind `Text`).
  - **`TokenSequenceNavigation.MacroLinkBeatsReference`** (K4+K3 on one token): `int c = lnk_ref!($def[[target]] $use[[target]]);`
    - definition at `use` gives `def`, not `lib::target`;
    - definition at `def` gives `lib::target`'s name (K3);
    - highlights at `use` are exactly the two ranges;
    - `getHover` at `use` still gives `HI->Name == "target"` (K4 does not touch hover).
  - **`TokenSequenceNavigation.MacroLinkDisagree`:** the `dep_link` code. `locateSymbolAt` and `findDocumentHighlights` at the use are empty.
  - **`TokenSequenceNavigation.MacroLinkJoinedHighlights`:** `vars!($decl[[zz]] $use[[zz]]);` with `int other = $cpp[[zz]];`.
    - Before implementing, record the kinds `findDocumentHighlights` gives at `cpp` today (the AST path already answers there with `decl` and `cpp`), and pin them. Expected: `Write` for `decl` (a declaration with an initializer) and `Read` for `cpp`.
    - After: highlights at `use` and at `cpp` are both exactly `decl`, `use` and `cpp`, with `use` of kind `Text` and the other two of the pinned kinds.
    - Definition at `use` gives `decl`.
- [ ] **Step 2: Run them and see them fail** (link remarks are swallowed, so the table has no links).
- [ ] **Step 3: Implement.**
  - **Collector.**
    - In `macroRecordRemark`, `case MacroRecordKind::Link:` requires `HasArgs({DiagnosticsEngine::ak_uint})` and `Info.getNumRanges() == 2`. It sets `Record.K = Kind::Link`, `Record.Extent = Info.getRange(0)`, `Record.DefExtent = Info.getRange(1)` and `Record.Expansion = Info.getArgUInt(0)`.
    - In `HandleDiagnostic`, move `case MacroRecordKind::Link:` into the Invocation/Reference/Hover group. It neither sets nor clears `SwallowNotes`.
    - `build` gains `case MacroRecordRemark::Kind::Link`. Match a link to its invocation by `static_cast<unsigned>(R.Expansion)`, as `Invocation::Expansions` stores it (MacroRecords.cpp:147).
  - **Table.** `build` and the members per the rules above.
  - **XRefs.** The two K4 branches per the precedence above. Ranges come from `extentRange(Extent, SM)`; a `LocatedSymbol`'s URI is the main file's, as `locatedSymbolFor` makes it.
  - **`linkedDeclaration`.** In Rename.cpp and `refactor/Rename.h`, per the Interfaces.
- [ ] **Step 4: Run** `ClangdTests --gtest_filter='MacroRecords.*:TokenSequenceNavigation.*:Hover.*:DocumentHighlights.*:HighlightsTest.*'`, then the clangd lit dir.
- [ ] **Step 5: Commit** `[clangd] K4: macro links serve go-to-definition and document highlight`.

### Task 3: K4 rename: group rename, the join, refusals

**Files:**
- Modify: `clang-tools-extra/clangd/refactor/Rename.cpp`:
  - `rename()`: a K4 arm first, before slice 2's K3 arm and `spelledIdentifierTouching`;
  - new `renameMacroLinkGroup`;
  - new `joinMacroLinks`, called from `renameWithinFile`.
- Modify: `clang-tools-extra/clangd/MacroRecords.cpp` (`unprovenOccurrences`).
- Test: `RenameTests.cpp` (`RenameTest.*`, `CrossFileRenameTests.*`).

**Interfaces:**
- Consumes (slice 2, Task 6):

  ```cpp
  llvm::Error macroRenameError(llvm::StringRef FilePath,
                               const QuoteTokenOccurrence &Occurrence,
                               llvm::StringRef Reason);
  // "Cannot rename symbol: macro invocation would not be updated in file {0} at {1}:{2} ({3})"
  std::vector<MacroRecordTable::Unproven> MacroRecordTable::unprovenOccurrences(
      llvm::StringRef Name, llvm::ArrayRef<syntax::Token> Spelled,
      const SourceManager &SM, llvm::function_ref<bool(unsigned Offset)> Proven) const;
  std::vector<std::pair<unsigned, unsigned>>
  macroInvocationExtents(llvm::ArrayRef<syntax::Token> Toks, const SourceManager &SM);
  ```

  Also consumed:
  - `quoteOccurrence(SM, Loc)`;
  - slice 2's rename rules 1-4 and their reasons;
  - slice 2's K3 adjustments in `renameWithinFile` (rename-through edits added; "K3 beats an anchor" removals).
- Consumes (Task 2): `link`, `linkGroup`, `linksDisagree`, `isLinkDefinition`, `links`, `linkedDeclaration`.
- Produces (static in `Rename.cpp`):

  ```cpp
  /// A rename started on a member of an agreeing link group whose definition
  /// names no C++ declaration: edits every member, main file only.
  static llvm::Expected<RenameResult>
  renameMacroLinkGroup(ParsedAST &AST, SourceLocation Loc,
                       llvm::ArrayRef<MacroRecordTable::Extent> Group,
                       llvm::StringRef NewName, llvm::StringRef MainFilePath);
  /// After an entity rename's main-file locations are computed: adds the members
  /// of every agreeing group whose definition is edited (as
  /// SM.getComposedLoc(Main, E.Begin), deduplicated as applyMacroReferences does,
  /// Rename.cpp:925-929), and refuses as below.
  static llvm::Error joinMacroLinks(ParsedAST &AST, llvm::StringRef OldName,
                                    llvm::StringRef MainFilePath,
                                    std::vector<SourceLocation> &Locs);
  ```

- **The rule** (it extends slice 2's; the reasons are exact strings, all through `macroRenameError`).
  1. **The cursor touches a link member** (checked first):
     - **a disagreeing group** refuses at the cursor token with `the links at the token disagree`;
     - **when `linkedDeclaration` of the group's root (Task 2) is non-null**, the rename is that declaration's entity rename, as if started at the root. `CurrentIdentifier` is the cursor member's range. The join (rule 2) edits the cursor's use. A K4 arm before the K3 arm sets `CurrentIdentifier` to the cursor member's range and `DeclsUnderCursor` to `{canonicalRenameDecl(linkedDeclaration(root))}`, then falls into the common tail, as the K3 arm does. No `renameDecl` helper.
     - **otherwise `renameMacroLinkGroup`:**
       - every member must be spelled like the cursor's token, else `the linked tokens are spelled differently` (at the first that differs);
       - the new name: equal to the old gives `ReasonToReject::SameName`; failing `mayBeValidIdentifier(NewName, false)` gives `InvalidName::BadIdentifier`; C++ keywords are accepted (the DSL decides what a name may be: `html!` has `<template>`);
       - the invocation is the innermost `macroInvocationExtents` extent containing every member;
       - `unprovenOccurrences(OldName, Spelled, SM, Proven)`, with `Proven` built as slice 2's is. Extract the decl-independent part of slice 2's `Proven` lambda (inactive-region skip, a quote resolved to one symbol, `referencedTokenOffsets`) into one helper used by both, with no behaviour change; `renameMacroLinkGroup` adds `Proven(O)` true outside that invocation's extent. (Agreeing K3 references are proven inside `unprovenOccurrences`, MacroRecords.cpp:314, not by `Proven`.) Links prove themselves (rule 3). The first unproven occurrence refuses with its reason;
       - the result: `GlobalChanges` with the main file only, one char-range `tooling::Replacement` per member, `LocalChanges` the member ranges, `Target` the cursor member's range, `Placeholder` the old spelling. The index is not consulted (DSL names are not indexed; the design's non-goal "cross-file rename for DSL tokens");
       - `prepareRename` takes the same path with its placeholder name.
  2. **The join** (`joinMacroLinks`) runs in `renameWithinFile` right after `applyMacroReferences` (:1551), before the replacements are built. Rule 3 (link members proven in `unprovenOccurrences`) is what lets `checkMacroInvocationTokens` pass the linked uses before the join adds them. The robustness check that `CurrentIdentifier` is edited (:1974-1988) then sees the cursor's use. Its refusals get the file path (`macroRenameError(MainFilePath, ...)`):
     - an edit whose extent equals a member that `isLinkDefinition` accepts adds every member of its group, deduplicated by offset. This also applies when slice 2's `rename_through` produced the edit;
     - an added member not spelled `OldName` refuses with `the linked tokens are spelled differently`;
     - an edit on a member of a disagreeing group refuses with `the links at the token disagree`;
     - an edit on a member that is only a use, while no definition of its group is edited, refuses at that use with `the token is linked to L:C, which is not renamed`. `L:C` is the 1-based position of `link(use)` (Review Focus 4).
  3. **`unprovenOccurrences`:** an old-name token touched by an agreeing link member is proven. A token covered only by disagreeing links gets no proof from them, and the invocation rule decides.
  4. **Other files:** unchanged. Slice 2's rule 4 refuses an old-name token in another file's invocation.

- [ ] **Step 1: Check that no existing refusal test flips.** List every refusal expectation in `RenameTests.cpp` whose token is inside a `name!(...)` extent that Task 1's macros or Task 4's examples could link. Expect none: today's link-free macros record no link. If one flips, stop and report before Step 3.
- [ ] **Step 2: Write the failing tests** (shared macros of the File structure section):
  - **`RenameTest.MacroLinkGroup`:** `int a = lnk!($d[[name]] $u[[name]]);`
    - renaming at either to `title` gives one file, two edits with text `title`, `Placeholder == "name"`, and `Target` the cursor's range;
    - the same call with `NewName` `__clangd_rename_placeholder` (ClangdServer's `prepareRename` call) succeeds with the same `LocalChanges` and `Placeholder == "name"`.
  - **`RenameTest.MacroLinkNewName`:**
    - `name` refuses with `new name is the same as the old name`;
    - `1x` refuses with `the chosen name "1x" is not a valid identifier`;
    - `class` succeeds with two edits.
  - **`RenameTest.MacroLinkBeatsReference`:** `lnk_ref!(target target)`.
    - From the second token: two edits (the group), not slice 2's `the macro does not rename 'lib::target' through this token`.
    - Renaming `lib::target` from its declaration: one edit, the declaration.
  - **`RenameTest.MacroLinkJoinsDeclaration`:** `vars!($d[[zz]] $u[[zz]]);` with `int other = $c[[zz]];`. Renaming from `c`, from `u` and from `d` each gives the same three edits.
  - **`RenameTest.MacroLinkJoinsField`** (Step 1 item 7's probe decides; `DISABLED_` if it fails, #570). The macro `__macro fields(token_sequence ts) { (void)mx::__link(ts[3], ts[1]); return @@{ struct \(ts[0]) { int \(ts[1]); }; }; }` with `fields!(rec $d[[xx]] ; $u[[xx]]);` and `int r = rec{}.$c[[xx]];`. Renaming from each gives three edits. If the probe fails, mark it `DISABLED_` with a pointer to #570, and say so in #560.
  - **`RenameTest.MacroLinkJoinsReferenceRenameThrough`:** a macro refers `ts[0]` to `lib::target` with `rename_through` and links `ts[1]` to `ts[0]`, on `(target target)`. Renaming `lib::target` from its declaration gives three edits (declaration and both tokens). Renaming from the second token gives the same three.
  - **`RenameTest.MacroLinkUseOnlyRefuses`:** a macro refers `ts[1]` (not `ts[0]`) to `lib::target` with `rename_through`, and links `ts[1]` to `ts[0]`, on `(target target)`. Renaming `lib::target` refuses at `ts[1]` with `(the token is linked to L:C, which is not renamed)`, where `L:C` is `ts[0]`.
  - **`RenameTest.MacroLinkLocatedErrorRefusesUnlinkedToken`** (Review Focus 1): `lnk_err!(name name name)`. Renaming at the first token refuses at the third with `(the invocation reported an error and the token has no record)`. Control: `lnk!(name name name)` renames with two edits, and the third token is unchanged.
  - **`RenameTest.MacroLinkSameSpelledEntity`** (Review Focus 2): `int name = 0;` with `int a = lnk_err!(name name) + name;`.
    - Renaming the variable from its declaration gives two edits (declaration and the C++ use after the invocation), with no refusal.
    - The group rename at the invocation's first `name` gives two edits, both inside the invocation.
  - **`RenameTest.MacroLinkNestedPairs`** (Review Focus 3): `nest!($o[[a]] $i[[a]] $ie[[a]] $oe[[a]])`.
    - At `i`: edits exactly `i` and `ie`.
    - At `oe`: edits exactly `o` and `oe`.
  - **`RenameTest.MacroLinkTruncatedRefuses`:** Task 1's `many_links` (4097 links from `ts[1]` to `ts[0]`) on `many_links!(def def def)`. Renaming at the first token refuses at the third with `(the invocation's records were truncated)`. Control: `lnk!(def def def)` renames with two edits.
  - **`RenameTest.MacroLinkDisagreeRefuses`:** the `dep_link` code. Renaming at the use refuses with `(the links at the token disagree)`.
  - **`RenameTest.MacroLinkSpellingDiffers`:** `lnk!(abc xyz)` refuses with `(the linked tokens are spelled differently)`.
  - **`RenameTest.MacroLinkThroughPPArgument`:** `int b = ID(lnk!($d[[name]] $u[[name]]));` gives two edits, at the spelled tokens.
  - **`CrossFileRenameTests.MacroLinkInOtherFileRefuses`** (setup of slice 2's `CrossFileRenameTests.MacroInvocationInOtherFileRefuses`):
  - Add `__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return ^^{ 0 }; }` to `MacroRecordLibHeader` (it uses `^^`, not `@@`).
  - `b.cc`: `int u = lib::target + lnk!($tok[[target]] target);`.
  - Expect `macroRefusal(testPath("b.cc"), B.range("tok"), "the invocation is in another file")`.
  - A guard: it passes before Task 3, because slice 2's rule 4 already refuses; Step 2 records it as such.
- [ ] **Step 3: Run them and see them fail.**
- [ ] **Step 4: Implement** per the rule.
- [ ] **Step 5: Run** `ClangdTests --gtest_filter='RenameTest.*:CrossFileRenameTests.*:PrepareRename*:MacroRecords.*'`, then the clangd lit dir.
- [ ] **Step 6: Commit** `[clangd] K4 rename: a link group renames together, and a linked declaration takes its uses along`.

### Task 4: `html!` and `sql!` adopt `__link`

**Files:**
- Modify: `cxx26/examples/macros/include/html.h` (`end_tag`).
- Modify: `cxx26/examples/macros/include/sql.h` (`from_clause`, `check_qualifier`).
- Test:
  - `clang/test/Reflection/macro-examples/html.cpp`, `sql.cpp`;
  - replay `example-html`, `example-sql` (`t.cpp`, `steps.json`, `expect`);
  - `libcxx/test/std/experimental/token-injection/examples/` run tests (unchanged; they must pass).

**Interfaces:**
- Consumes: `__link` (Task 1), clangd K4 (Tasks 2 and 3), `__refers_to` (slice 2).
- Produces:
  - **`html!` (`end_tag`).** `(void)mx::__link(t_[name_at], open_.back().at);` immediately before `close_top()`:
    - in the `matches_top` branch;
    - in the "named further out" branch, after the loop that reports the elements above.

    No link for a void element's end tag, an end tag with nothing open, or a mismatched end tag. Those tokens keep slice 2's K3 record and its rename refusal.
  - **`sql!`.**
    - `from_clause`, after the alias's role: `if (table_known_) (void)mx::__refers_to(t_[alias_at_], table_.type);`
    - `check_qualifier`, aliased branch on a match: `(void)mx::__refers_to(t_[q], table_.type); (void)mx::__link(t_[q], t_[alias_at_]);`
    - No link for a wrong alias (the error path) or an unknown table (`resolve` is not called).

- [ ] **Step 1: Write the failing tests.**
  - **`sql.cpp`'s REF block (slice 2).** Update it (:292-295) to the parse order, because Task 4's alias records add four `entity='shop::users' rename=0` remarks to CASE_REF line 127 (`SELECT u.name, u.age FROM users AS u WHERE u.age > {min_age}`) that `--implicit-check-not='remark: macro reference'` would otherwise reject:

    ```
    // REF: sql.cpp:127:59:{127:59-127:64}: remark: macro reference entity='shop::users' rename=1 expansion=
    // REF: sql.cpp:127:68:{127:68-127:69}: remark: macro reference entity='shop::users' rename=0 expansion=
    // REF: sql.cpp:127:40:{127:40-127:41}: remark: macro reference entity='shop::users' rename=0 expansion=
    // REF: sql.cpp:127:42:{127:42-127:46}: remark: macro reference entity='shop::users::name' rename=1 expansion=
    // REF: sql.cpp:127:48:{127:48-127:49}: remark: macro reference entity='shop::users' rename=0 expansion=
    // REF: sql.cpp:127:50:{127:50-127:53}: remark: macro reference entity='shop::users::age' rename=1 expansion=
    // REF: sql.cpp:127:76:{127:76-127:77}: remark: macro reference entity='shop::users' rename=0 expansion=
    // REF: sql.cpp:127:78:{127:78-127:81}: remark: macro reference entity='shop::users::age' rename=1 expansion=
    ```

    The comment at :290 becomes: "an alias (u) refers to the table without rename_through: the macro does not rename the table through it." No other example test changes: the html.cpp REF and FAILREF RUNs match only `remark: macro reference`, and no other example RUN uses `-Rmacro-record` on html or sql.
  - **`html.cpp`.**
    - Add `#elif defined(CASE_LINK)` as the last branch of the `#if` chain, just before its `#endif`.
    - Check first that no absolute `html.cpp:N` or `%s:N` reference points below the insertion line (at HEAD the `#endif` is at 120, and all are at line 114 or above). If one does, update it.
    - Append at the end of the file: `// RUN: not %clang <html.cpp prefix> -ferror-limit=0 -DCASE_LINK -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=LINK --implicit-check-not='remark: macro link'`. `<html.cpp prefix>` is the prefix of the file's existing RUN lines, up to `-fsyntax-only`.
    - Ranges below are written `{B-E}{B'-E'}` for `{[[# @LINE - k]]:B-[[# @LINE - k]]:E}{[[# @LINE - k]]:B'-[[# @LINE - k]]:E'}`, and each remark line begins `[[# @LINE - k]]:B:`.
    - The block, each line followed by its checks:
      - `#define ID(x) (x)`
      - `std::string linked = html!(<ul><li>"a"</li><br/></ul>);`:
        - `LINK: [[# @LINE - 1]]:41:{[[# @LINE - 1]]:41-[[# @LINE - 1]]:43}{[[# @LINE - 1]]:33-[[# @LINE - 1]]:35}: remark: macro link expansion=[[#H1:]]`
        - `LINK: [[# @LINE - 2]]:51:{[[# @LINE - 2]]:51-[[# @LINE - 2]]:53}{[[# @LINE - 2]]:29-[[# @LINE - 2]]:31}: remark: macro link expansion=[[#H1]]`
        - `LINK: remark: macro invocation status=0 expansion=[[#H1]] truncated=0`
      - `std::string nested = html!(<div><div>"x"</div></div>);`: inner first, `{43-46}{34-37}`; then outer, `{49-52}{29-32}`.
      - `std::string outer = html!(<div><p>"x"</div>);`: `{40-43}{28-31}`, then `status=1`.
      - `std::string mismatch = html!(<ul></ol>);`: no link, `status=1`.
      - `std::string single = html!(<div/>);`: no link, `status=0`.
      - `std::string wrapped = ID(html!(<p>"x"</p>));`: `{40-41}{33-34}`.
      - Each line's checks use its own `[[# @LINE - k]]` and an expansion capture. The unlinked lines check their invocation remark, so the `--implicit-check-not` covers them.
  - **`sql.cpp`.** The same placement and range notation (the `#endif` is at 138, absolute references at 136 or above). Two RUN lines, `LINK` (as above) and `ALIASREF` (same command, `--check-prefix=ALIASREF`, no implicit check).
    - `#define ID(x) (x)` is not needed.
    - `auto linked = sql!<^^shop>(SELECT u.name FROM users AS u WHERE u.age > 1 ORDER BY u.age);`:
      - `LINK`: `{35-36}{56-57}`, then `{64-65}{56-57}`, then `{83-84}{56-57}`, then `status=0`;
      - `ALIASREF` uses ordered lines, with `--implicit-check-not="rename=0"`. Each is `remark: macro reference entity='shop::users' rename=0`, with its `{L:C-L:C}` range: 56, 35, 64, 83, then `ALIASREF: remark: macro invocation status=0`.
    - `auto linked_error = sql!<^^shop>(SELECT u.agee FROM users AS u);`: `LINK` `{41-42}{62-63}`, then `status=1`. `ALIASREF`: `rename=0` at 62, 41, then `status=1`.
    - `auto other_alias = sql!<^^shop>(SELECT v.name FROM users AS u);`: no link, `status=1`. `ALIASREF`: `rename=0` at 61, then `status=1`.
    - `auto table_qualifier = sql!<^^shop>(SELECT users.name FROM users);`: no link, and `LINK: [[# @LINE - 1]]:44:{[[# @LINE - 1]]:44-[[# @LINE - 1]]:49}: remark: macro reference entity='shop::users' rename=1`, then `status=0`. Slice 2 adds that record; this check guards it.
    - `auto unknown_table = sql!<^^shop>(SELECT u.name FROM usres AS u);`: no link, `status=1`. `table_qualifier` (rename=1 only) and `unknown_table` (table unknown) have no `rename=0` remark.
    - Pin each line's error text with a `LINK:` line before its invocation remark (`unknown column 'agee' in 'users'; did you mean 'age'?`, `unknown alias 'v'`, `unknown table 'usres'; did you mean 'users'?`).
  - **Replay `example-html`.** New lines after slice 2's line 17 (renumber everything below if slice 2 landed a different count):
    - 18: `auto nested = html!(<div><div>"x"</div></div>);`
    - 19: `auto outer = html!(<div><p>"x"</div>);`

    Steps (`col` in `steps.json` = column - 1):
    - `definition-end-tag` (`textDocument/definition`) at 4:76: `must-contain 1 results`, `must-contain 4:20`. Red after slice 2: the `html.h` location of `html_lib::tag::ul`.
    - `definition-end-li` at 4:66: `must-contain 1 results`, `must-contain 4:53`.
    - `highlight-pair` (`textDocument/documentHighlight`) at 4:76: `must-contain 2 results`, `must-contain 4:20`, `must-contain 4:76`. Red: every `ul` reference of the file.
    - `rename-tag-pair` at 4:20, `newName` `ol` (new; slice 2 leaves 4:20 unpinned and pins its refusal at `br` 4:70, unchanged here): `must-contain 2 edits`, `must-contain 4:20`, `must-contain 4:76`, `never-contain would not be updated`.
    - `rename-mismatch` (a guard: passes before; no link on a mismatch) at 5:24: `must-contain the macro does not rename 'html_lib::tag::ul' through this token`, `never-contain edits`.
    - `definition-wrapped` at 13:43: `must-contain 1 results`, `must-contain 13:26`.
    - `rename-nested-inner` at 18:27, `newName` `section`: `must-contain 2 edits`, `must-contain 18:27`, `must-contain 18:36`, `never-contain 18:22`, `never-contain 18:42`.
    - `definition-outer` at 19:33: `must-contain 1 results`, `must-contain 19:21`.
    - `rename-outer` at 19:21, `newName` `section`: `must-contain 2 edits`, `must-contain 19:21`, `must-contain 19:33`, `never-contain would not be updated` (status 1, every `div` linked).
    - `diagnostics must-contain 1:19:26-27:Element <p> is not closed (fix available)`.
  - **Replay `example-sql`.** New line 15 (after slice 2's 14):
    - `auto broken_alias = sql!<^^shop>(SELECT u.email FROM users AS u WHERE u.name = AND u.name = "x");`
    - It reports at `AND` and stops parsing, so the last `u` (15:84) has no record.

    Steps:
    - `definition-alias` at 5:30: `must-contain 1 results`, `must-contain 5:58`, `never-contain 3:45`. Before the change, record what definition and hover give at 5:30. The steps are red through `must-contain 5:58` and `### struct` whatever they give. Correct the Deviations sentence (the alias bullet's probe of 2026-12-14, which predates slice 2 Task 10's Selection change) to the observed answer.
    - `definition-alias-where` at 5:88: `must-contain 1 results`, `must-contain 5:58`.
    - `definition-alias-def` at 5:58: `must-contain 1 results`, `must-contain 3:25` (K3: the table).
    - `hover-alias` at 5:30:
      - `must-contain ### struct --- ```cpp // In namespace shop struct users`
      - `never-contain std::string name` (as example-sql/expect:50 does).
    - `highlight-alias` at 5:58: `must-contain 5 results`, then `must-contain` each of 5:30, 5:38, 5:58, 5:66 and 5:88.
    - `rename-alias` at 5:30, `newName` `usr`: `must-contain 5 edits`, the same five positions, `never-contain would not be updated`.
    - `rename-broken-alias` at 15:63, `newName` `usr` (Review Focus 1): `must-contain macro invocation would not be updated`, `must-contain at 15:84 (the invocation reported an error and the token has no record)`, `never-contain edits`.
    - `diagnostics must-contain 1:15:80-83:Expected a column, a literal or '{expression}'`.
    - `rename-table` is unchanged: line 10's `users` (10:45) is the first unproven token in file order. Line 15's `users` (15:54) is proven by its record and never reached.
    - `rename-age` is unchanged (line 15 has no `age`).
    - `highlight-table` at 5:49 (the table token): `must-contain 5:49`, `must-contain 5:30`, `must-contain 5:58` (alias tokens listed through the alias K3; Deviations).
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement** per the Interfaces.
- [ ] **Step 4: Run.**
  - `llvm-lit -sv clang/test/Reflection/macro-examples`;
  - libc++ `libcxx/test/std/experimental/token-injection`;
  - the examples build and ctest;
  - the full replay.
- [ ] **Step 5: Commit** `[examples] html! links end tags to start tags; sql! links alias uses to the alias`.

### Task 5: Docs, gate, editor check, cost, close

**Files:**
- Modify:
  - `clang/docs/LanguageExtensions.rst`, section "Macro diagnostics and editor roles (fork extension)";
  - `cxx26/examples/macros/README.md`;
  - `libcxx/utils/vocabulary_allowlist.txt` (if the audit asks).

- [ ] **Step 1: Docs.**
  - **`LanguageExtensions.rst`:**
    - `__link` and what it returns;
    - the `macro link` remark. Replace rst:1983 (it says the remark "is reserved: nothing emits it yet, and clangd ignores it") with the remark, its two ranges (the use, then the definition) and the expansion;
    - in rst:1985-1994, add links: they are delivered as references and hovers are; at most 4096 per evaluation; the order is "... references, hovers, links and completion candidates"; and in SFINAE "no reference, hover or link is emitted";
    - the clangd behaviour: definition and highlight from a use, the definition rule, the precedence (add the K4 precedence to rst:2000-2003);
    - the rename additions (after rst:2022): group rename, the join, and the three new reasons (`the links at the token disagree`, `the linked tokens are spelled differently`, `the token is linked to L:C, which is not renamed`).
  - **README:**
    - remove the limits-column items "end tag not linked to its start tag (K4)" (`html!`) and "alias not linked (K4)" (`sql!`);
    - keep `regex!`'s "`\k<name>` not linked (K4)", now pointing at #561;
    - shorten the "K4: no link between two tokens of the invocation" bullet to the backreference;
    - update the K→issue sentence.
  - Commit `[docs] K4 __link, macro links in clangd, the rename additions`.
- [ ] **Step 2: Gate,** on the last commit, in this order. Any failure stops the gate, except a failure owned by another session and attributed against the BASE results: that one is recorded and the gate continues (at the time of writing: `CFG.RangeBasedForOverDependentType`, `TransferTest.ExpansionStatementInFunctionTemplateInstantiation` and the clang-tidy dataflow abort):
  1. `nice ninja -C build-llvm -j6`
  2. `nice ninja -C build-llvm -j6 clang-test-depends ClangUnitTests ClangdTests`
  3. `cxx26/dev/testrun.sh check-clang`
  4. ClangdTests (all)
  5. clangd lit
  6. libc++ `libcxx/test/std/experimental/token-injection libcxx/test/libcxx/meta` at `std=c++29`, cache wiped
  7. the full replay (`done` count equal to the scenario count, empty FAIL)
  8. `ninja -C build-examples -t clean`, then the examples build with ctest

  Record each step's result for the closing comment.
- [ ] **Step 3: Vocabulary audit.** Assemble the include dir and clone the draft as in slice 2 Task 13 Step 3, then run `python3 -I libcxx/utils/vocabulary_audit.py --draft <draft> --sd6 libcxx/utils/sd6_lib_macros.txt --allow libcxx/utils/vocabulary_allowlist.txt --clang build-llvm/bin/clang++ --include <dir> --std c++29` (extension names are checked only at `c++29`; the default is `c++26`). Expected: at `--std c++29`, the same 114 baseline entries (staged C++29 papers, as in slice 2) and no `__link`; at the default c++26, `0 unexplained entries`. `__link` is allowed by Task 1.
- [ ] **Step 4: Neovim check.** Run `cxx26/dev/nvim-check/run.sh` on the two scenarios' `t.cpp` files and grep:
  - `example-html`: `'^TOKEN 4:76:2:class[ :]'` and `'^TOKEN 18:36:3:class[ :]'` (K4 does not recolour);
  - `example-sql`: `'^TOKEN 5:30:1:variable[ :]'`, `'^TOKEN 5:58:1:variable:declaration'` (the alias's K3 does not override its role), and `'^DIAG 15:80 '`;
  - `grep -c 'macro link'` on both outputs is `0`: link remarks never reach the editor.

  `LEGEND` is unchanged from slice 2.
- [ ] **Step 5: Cost.**
  - Run `cxx26/dev/macro-examples/measure-clangd.sh build-llvm/bin/clangd html 300` and `sql 100`. Compare with slice 2's cost table (ledger L343: html 300 delta 820 ms, sql 100 delta 162280 ms).
  - `clang/test/Reflection/macro-examples/Inputs/gen_large.py html 300` is the K4 measurement (one link per end tag).
  - `gen_large.py sql 100` has no alias, so it measures zero links. Say so in the table, rather than changing the generator.
  - Compile side: the median of three `build-llvm/bin/clang++ <flags> -fsyntax-only` runs on `gen_large.py html 300`, with and without `-Rmacro-record`.
  - Any delta that grew by more than 1 s gets a performance issue before the close.
- [ ] **Step 6: Prune** `Output/` under `build-llvm/tools/clang/test` and `build-libcxx/libcxx/test`.
- [ ] **Step 7: Close** (the executor's job, after advisor validation; the plan writer does not close). The push follows the owner's slice-2 decision: after the peer fix and one regate of the final SHA, `git push origin <SHA>:cxx29`. Until then, slice 3 stops after Step 6 and #560 stays open.
  - Ask the advisor to validate.
  - Push the final SHA by name and confirm `git ls-remote` equals it.
  - Then, chained with `&&`:
    - add two checkboxes to #561: "K4 `\k<name>` links a backreference to its group (moved from #560)" and "`format!`: a named argument goes to its use inside the string (K4 + K5; design section 2)";
    - comment on #560 with:
      - the drift-check amendments;
      - the rulings of this plan;
      - the gate table, the Neovim results and the cost table;
      - a pointer to #594 for the `sql!` keyword hover;
      - whether `MacroLinkJoinsField` ran or is disabled pending #570;
    - tick #560's checklist, with "`\k<year>` moved to #561";
    - close #560;
    - tick slice 3 on epic #565.

---

## Coverage

| Item | Where |
|---|---|
| Drift check against slice 2 | Task 1 Step 1 |
| K4 `__link` (compiler, libc++, allowlist, metafunction id) | Task 1 |
| `macro link` remark ID | consumed from slice 2 (added in Task 1 only if missing) |
| Link cap 4096, `truncated=1` | slice 2's `trimMacroRecords`; tested in Task 1 (`TRUNC`), Task 3 (`MacroLinkTruncatedRefuses`) |
| Delivery at status 0/1, nothing at 2 | Task 1 |
| Link disagreement (one failed), PCH, module | Task 1; Task 2 (`LinksDisagree`, `LinkAbsentInOneExpansionDisagrees`) |
| Preamble records lost | Task 2 (`MacroRecords.PreambleRecordsLost`) |
| clangd collector, `link`, `linkGroup` and the other new members | Task 2 |
| Go-to-definition, document highlight; K4 before K3 | Task 2 |
| K4+K3 on one token | Task 2 (`MacroLinkBeatsReference`), Task 3 (`MacroLinkBeatsReference`), Task 4 (`sql!` alias) |
| In-invocation rename | Task 3 |
| The join (C++ definition renames its linked uses) | Task 3 (VarDecl; FieldDecl after #570; K3 `rename_through`) |
| Disagreeing link refuses; rule 3 extended | Task 3 |
| `html!` end tag to start tag, rename of the pair | Task 4 |
| `sql!` alias use to `AS u`, rename of the alias | Task 4 |
| `regex!` `\k<year>` | ruling: slice 4 (#561 checkbox in Task 5) |
| `format!` named argument (K4) | ruling: slice 4 (#561 checkbox in Task 5) |
| LSP linked editing | ruling: non-goal (Deviations) |
| Hover, references, semantic highlighting with K4 | ruling: unchanged (Deviations) |
| `sql!` table-name qualifier K3 | slice 2; drift row Task 1 Step 1 item 9, guard check in Task 4 |
| #560 "update the examples; re-run their editor checks" | Task 4, Task 5 Step 4 |
| Docs, gate, vocabulary audit, Neovim, cost, close | Task 5 |
