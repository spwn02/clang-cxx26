# Macro example suite, slice 2 - Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the macro API its "meaning of DSL tokens and richer completion" additions:
- K3 `__refers_to`: a DSL token means a C++ entity;
- K8 `__note(info, message)`: a note at a C++ declaration;
- K9 `__hover`: hover text chosen by the macro;
- K10: snippet completion.

Fix the two clangd gaps #570 and #582 on the way. Then update `html!`, `sql!`, `qty!`, `tr!` and `tex!` to use the additions.

This plan also lands the record architecture that slices 3 (K4) and 4 (K5/K6) build on. It does so once: one diagnostic group, one predicate, one buffer, one range mapper, one invocation record, one clangd table, and one rename rule.

**Architecture:**
- **Records.** Every new record travels as a private remark in a new group `MacroRecord` (`-Rmacro-record`), like roles do.
  - The constant evaluator buffers a record while the macro body runs.
  - Sema re-emits each record with the expansion id, and closes every evaluated invocation with an invocation record: status, expansion id, truncation flag, and the invocation's extent as a source range.
- **clangd.** clangd collects the records in `StoreDiags`, builds a `MacroRecordTable` per `ParsedAST`, and consults it before SelectionTree in hover, navigation, references, highlight, semantic highlighting and rename.
- **Rename.** Rename gains one rule for identifiers in macro invocations. An occurrence of the old name inside an invocation is edited, skipped or refused, depending on what clangd can prove about it.
- **#570** is a SelectionTree claim fix for the marker of a declaration invocation. **#582** is two changes in semantic highlighting.

**Tech Stack:**
- Language and API: C++29 fork (`-std=c++29`, P4380 expression macros, P2996 reflection), `<__meta/token_locations.h>` (`std::meta::__x`).
- Compiler: clang Sema and the constant evaluator (`ExprConstant.cpp`, `ExprConstantMeta.cpp`).
- clangd: Diagnostics, ParsedAST, Hover, XRefs, Rename, SemanticHighlighting, Selection, CodeComplete.
- Tests: clang lit + FileCheck, libc++ lit, ClangdTests, the clangd replay harness, `cxx26/dev/nvim-check`.

**Spec:** `cxx26/dev/macro-examples/macro-examples-design.md`:
- the "API additions" rows K3, K8, K9 and K10, and the precedence and rename paragraphs after the table;
- "Documented limit", "Anti-goals" and "Evidence per slice";
- the example sections for `html!`, `sql!`, `qty!`, `tr!` and `tex!`.

Slice 1's plan (`slice-1-plan.md`) holds unless restated here.

**Issues:**
- #559, slice 2 (this plan); epic #565.
- Folded in: #570 (navigation inside a declaration macro) and #582 (macro name highlighted `function`; type name highlighted as a constructor).
- Gaps found go to #559 as comments.

Execution: subagent-driven (owner's choice for slice 1)

## Global Constraints

- **Scratch.** `T` = the executor's job scratch directory (never inside the repo). Scratch files, probes and logs go under `$T/...`.
- **C++29 only.** Tests are `-std=c++29`. libc++ tests under `libcxx/test/libcxx/meta/` carry their own `UNSUPPORTED: c++03, ..., c++26` line.
- **New names.** There are two new names: `std::meta::__x::__refers_to` and `std::meta::__x::__hover`.
  - `__note` gains an `info` overload, and `__complete` gains a trailing `bool __snippet = false`.
  - Everything is declared only in `<__meta/token_locations.h>`. Nothing is exported by `<meta>` or `import std;`.
  - The allowlist (`libcxx/utils/vocabulary_allowlist.txt`) gains `extension-name std::meta::__x::__refers_to` and `extension-name std::meta::__x::__hover` after `__complete` (Tasks 4, 8), and `extension-option -Rmacro-record` after `-Rmacro-role` (Task 1). The audit checks extension names only at `--std c++29` (its default is `c++26`), so Task 13 runs it with `--std c++29`.
- **Metafunction ids** (position-indexed, never reordered): append `__metafn_macro_refers_to`, then `__metafn_macro_hover`, after `__metafn_macro_recover` in `libcxx/include/__meta/metafunction_ids.h`. Add the two table entries, in the same order, at the end of `Metafunctions[]` in `clang/lib/AST/ExprConstantMeta.cpp`.
- **Remarks** (private transport, new group `def MacroRecord : DiagGroup<"macro-record">;`):

  | ID | Text | Source ranges |
  |---|---|---|
  | `remark_macro_invocation` | `macro invocation status=%0 expansion=%1 truncated=%2` | the invocation extent, from the macro name to the closing bracket (a char range) |
  | `remark_macro_reference` | `macro reference entity=%q0 rename=%1 expansion=%2` | the token extent (a char range) |
  | `remark_macro_hover` | `macro hover text=%0 expansion=%1` | the token extent (a char range) |
  | `remark_macro_link` | `macro link expansion=%0` | use, then definition (no emitter until slice 3) |
  | `remark_macro_completion` (existing, `MacroRole` group) | `... documentation=%4 snippet=%5` | none |

  - Status values: 0 expanded; 1 located error and the body returned (records delivered); 2 failed (no records); 3 deferred to instantiation.
  - `%q0` is a `NamedDecl *` argument (`ak_nameddecl`). Clang prints it quoted: `entity='lib::target'`, and an unnamed parameter as `entity=''` (controller rulings, Tasks 4 and 5). `rename`, `truncated` and `snippet` are 0 or 1.
  - The remark's location is the begin of its first range.
- **Caps per evaluation:**
  - references: 4096;
  - hovers: 1024, each text cut at 4096 bytes on a UTF-8 boundary, 256 KiB of hover text in total. The total counts text after the cut. A hover whose text would cross the total is dropped, not cut, and so is every later one;
  - links: 4096 (slice 3).

  The evaluator keeps at most cap + 1 records of a kind. Sema emits at most the cap, and sets `truncated=1` when it dropped any record.
- **Delivery** follows K2:
  - references and hovers are emitted on success, and after located errors when the body returned (status 1);
  - with status 2 nothing is emitted except the invocation record;
  - completion candidates keep slice 1's rule (success only).
- **Emission in Sema.** Every macro record remark (role, completion, invocation, reference, hover; link in slice 3) is emitted through one helper, `emitMacroRecordRemark` (Task 2).
  - The helper calls `S.getDiagnostics().Report(Loc, PD.getDiagID())` and `PD.Emit(...)`, after `S.Context.setPrintingPolicy(S.getPrintingPolicy())` as `Sema::EmitDiagnostic` does. It skips `Sema::EmitDiagnostic`, which calls `PrintContextStack()` after every emitted non-note diagnostic, remarks included.
  - Reason (probe 2026-12-14). With `-Rmacro-role`, a role remark in a template instantiation is followed by the "in instantiation of" note, and the next real error at that depth gets none. Without the flag, the note follows the error. clangd always passes the flags and drops the remark, so the error lost its context in the editor. Once every invocation emits a record, this would happen after any macro invocation in a template.
  - In a SFINAE context (`S.isSFINAEContext()`), the helper calls `S.Diag(Loc, PD)` as today, so the trap still suppresses the remark.
  - Order within one expansion: located items, roles, references, hovers, completions, then the invocation record. For roles and completions this is today's order.
- **Legend unchanged.** No new semantic-token type or modifier. K3 colours a token through an existing kind (`kindForDecl`).
- **Valid programs keep their meaning.** No record changes code generation. A program that calls none of the new functions compiles exactly as before.
  - Exception 1: the completion remark text gains ` snippet=0`.
  - Exception 2: `-Rmacro-record` prints remarks only when asked for.
- **Pending Sema.h edits** (carried to the next plan that changes `clang/include/clang/Sema/Sema.h`; no slice-2 task touches it):
  - the `BuildExpressionMacroExpansion` declaration comment says the result is "a RecoveryExpr of the recovery's type". Since #558, a `void` or placeholder recovery gives an untyped `RecoveryExpr` (#559 checklist item).
  - The `SemaExpr.cpp` half of that item is done in Task 2.
- **Builds and disk.**
  - Build with `nice ninja -C build-llvm -j6 <targets>` at most; use `-j4` when `free -g` shows under 16 GiB available.
  - Never start a build while a lit run uses the compiler. Never run two lit runs on one build at once.
  - Wipe `build-libcxx/libcxx/test/__config_cache__` before every libc++ lit run.
  - Prune `Output/` dirs after the gate, and check free disk space (`df -h .`) before a full build.
  - Task 1 changes `DiagnosticSemaKinds.td` and `DiagnosticGroups.td`, which rebuilds most of clang. It is the only `.td` change of this slice, and the meta-plan plans none in slices 3 and 4, so the K4 remark is added here.
- **Background work.** Run long commands with `run_in_background` and wait on the PID or on a `DONE` marker the command writes. Never `pgrep -f`/`pkill -f`. Arm a watchdog on every background job.
- **Lit scope.** A task that touches an example header or the record transport runs the whole `clang/test/Reflection/macro-examples` directory, not only the file it edited.
- **Replay evidence.** For every replay run, report `grep -c '^done '`, which must equal the number of scenarios run, and an empty `grep FAIL`.
- **Commits.** One per task (Task 1: two `[clang]` commits, the printer fix separate; Tasks 8 and 9: one `[clang]` and one `[clangd]` commit). Styles:
  - `[clang] ...`, `[clangd] ...`, `[libc++] ...`, `[examples] ...`, `[docs] ...`;
  - no `Co-Authored-By` or Claude trailers (owner rule).

  Do not push until Task 13's gate is green.
- **GitHub.** Always `gh ... -R spwn02/clang-cxx26`. No private project names in issue text. Closing #559 needs advisor validation (Task 13).
- **Tests.**
  - Red first: every step that adds behaviour first runs its new test and shows it fail.
  - Exact values: remark text, `{L:C-L:C}` from `-fdiagnostics-print-source-range-info`, hover text, LSP fields.
  - Every `never-contain` replay line sits on a step with a matching `must-contain`.
  - Every `CHECK-NOT` is bounded by positive checks, or backed by `--implicit-check-not`.
  - No refusal test is flipped to success. If a change makes an existing refusal test pass as a rename, stop and report it.
  - A test that pinned a gap is flipped, never deleted.
- **Every new record kind gets these tests** (invocation in Task 2/3, reference in Task 4/5, hover in Task 8):
  - two expansions of one invocation that disagree, one of them failed;
  - a PCH and a module variant;
  - a pin that records from the preamble are lost.
- **Commands used throughout:**
  - clang lit: `build-llvm/bin/llvm-lit -sv <paths>`
  - libc++: `nice ninja -C build-libcxx -j6 cxx-test-depends` when `libcxx/include` changed, then `rm -rf build-libcxx/libcxx/test/__config_cache__ && libcxx/utils/libcxx-lit build-libcxx -sv --param std=c++29 <paths>`.
  - ClangdTests: `nice ninja -C build-llvm -j6 ClangdTests && build-llvm/tools/clang/tools/extra/clangd/unittests/ClangdTests --gtest_filter='<filter>'`
  - clangd lit: `build-llvm/bin/llvm-lit -sv clang-tools-extra/clangd/test`
  - replay: `bash cxx26/dev/clangd-replay/run-all.sh "$PWD/build-llvm/bin/clangd" > $T/replay.out 2>&1; grep -c '^done ' $T/replay.out; grep FAIL $T/replay.out`. Its exit code is unreliable.
  - examples build: `nice ninja -C build-examples -j6 && ctest --test-dir build-examples --output-on-failure`
  - Neovim: `cxx26/dev/nvim-check/run.sh FILE OUT`, then grep `OUT` (format in `cxx26/dev/nvim-check/README.md`).
  - Replay coordinates in this plan are the 1-based line:column of the token. `steps.json` takes 1-based lines and 0-based columns.
  - The standard probe flags: `-std=c++29 -nostdinc++ -isystem libcxx/include -idirafter build-libcxx/include/c++/v1 -I cxx26/examples/macros/include -fsyntax-only`.

## Deviations from the design and the meta-plan

Planning on 2026-12-14 settled these. An executor reading the spec follows the plan:

- **Fork bug fix: char-range ends in `-fdiagnostics-print-source-range-info` (Task 1).** `TextDiagnostic::emitDiagnosticLoc` measures a range's end with `SM.getExpansionRange(R.getEnd())`, which returns a token range even when `R` is a char range. So the printed end of a char range gains the length of the token that starts there. Probe 2026-12-14: `printf("ab %dcd\n", 1.0)` prints the format-specifier range `[14,16)` as `{3:14-3:18}`. Every `{L:C-L:C}` pin in this plan is a char range and is written with the true exclusive end. Today those pins would print one or more columns too far, and they pass only after Task 1's fix. This is an upstream candidate: the code is unchanged upstream, so file it there after the slice closes (an `[upstream-candidate]` note in #559).
- **Truncation signal.** Overflow is detected by count, as completion does today (the evaluator keeps cap + 1, Sema trims). There is no marker diagnostic and no change to `Expr::EvaluateMacroBody` (`Expr.h` stays untouched).
- **Status 1 proves only recorded or AST-proven tokens.** The meta-plan says an invocation "with records with status 0/1" proves its occurrences. In this plan:
  - in any invocation, an old-name token is proven when the spelled token is the location of an AST reference or declaration of ANY entity (edited only when that entity is the one renamed), a resolved quote token, or covered by an agreeing K3 record;
  - in a status-1 invocation, any other old-name token refuses;
  - only status 0 proves unrecorded tokens that the AST does not prove.

  Reason: the spec refuses for "an invocation whose expansion failed", and `sql!` stops parsing at its first error, so a later column has no record. The spec's test is that a token "cannot be proven to refer to something else", so a token the AST shows to be another entity's reference or declaration is proven. Example: `term` in `grammar!(typo { expr = trem; term = "x"; })` declares `typo::term` through the recovery. The meta-plan's "status 0/1" is to be read this way.
- **K3 disagreement.**
  - Records at one token with different entities give nothing (no hover, navigation or colour from K3), and a rename there refuses.
  - The same entity with different `rename` flags counts as `rename=0`.
- **K3 rename edits single tokens only.** A record that spans several tokens never edits. With `rename_through`, renaming its entity refuses ("the reference spans several tokens"). Without it, the record is skipped.
- **K3 colour applies to single-token records only.** A multi-token reference keeps the tokens' own colours. Roles colour ranges.
- **K3 beats an anchor.** A token covered by an agreeing K3 record without `rename_through` is not edited, even when an anchor's AST reference names it. Slices 3 and 4 rely on this rule.
- **K8 without a declaration.** `__note(info, msg)` for a reflection with no `NamedDecl` (a value, `^^int`, the global namespace) records nothing and returns `false`. It is not placed at the invocation.
- **K9 texts follow the token's hover.** The texts are appended, innermost first, after whatever hover the token has: the K3 entity, a resolved quote declaration, a declaration, or the expression with its type and value. They stand alone only where no other hover exists, such as a raw argument of a failed invocation. This follows the spec's `tex!` bullet (hover "also shows" the formula and the value) and its precedence paragraph. (The first draft dropped the expression hover; the review reversed that on 2026-12-14.)
- **K4 API reserved.** `MacroRecordTable::link`/`linkGroup` and the link collector are slice 3's. Slice 2 adds only the remark ID, and clangd swallows that remark.
- **Anchors.**
  - `html!` tag anchors and `qty!` unit anchors are replaced by K3. With an anchor, renaming `html_lib::tag::ul` rewrites markup, which the K3 row forbids, and K3 also reaches failed invocations. Cost: find-references and rename from the entity no longer list markup in other files. The spec's non-goal "cross-file find-references/rename for DSL tokens through the index" accepts this.
  - `sql!` table and column anchors stay, with K3 added. They feed the index, so cross-file rename of a column keeps editing other files' queries.
- **`tr!` completion documentation stays.** K9 covers hover on a written key. The completion menu still needs the message text while a key is chosen.
- **`sql!` ambiguous column:** a documented limit. The subset has one table per query (slice-0 plan call), so the error has no input. The K8 case is the type-mismatch note.
- **Ruling R7 (controller, 2026-12-14): `sql!` tables use `rename_through`, like columns.**
  - The dispatch named columns only. The spec's reason holds for tables too: the token is the entity's own name, so renaming it is a rename of the user's code.
  - A table-name qualifier gets the same record. In `check_qualifier`'s unaliased branch, `users` in `users.name` gets `__refers_to(t_[q], table_.type, true)`. Without it, a table rename would call the token "proven, not edited" (status 0) and leave `users.name` stale, so the query would then fail with `unknown alias`.
  - In `example-sql` a table rename still refuses. The failed query on line 10 stops in `select_list` before `FROM`, so it records no table (review probe 2026-12-14). Task 11 pins that refusal there, and pins the qualifier edit in the new `example-sql-rename` scenario.

## Review Focus

1. **An anchor plus a K3 record without `rename_through` on one token.**
   - Renaming the entity from its declaration edits the declaration and its C++ uses, but not the token.
   - Renaming from the token refuses.

   Test in Task 6 (`RenameTest.MacroReferenceWithoutRenameThroughBeatsAnchor`).
2. **Records from another SourceManager.** An implicit module build sends its remarks through the same `StoreDiags`. Neither roles nor records from it reach the table. Test in Task 3 (`MacroRecords.ImplicitModuleRecordsIgnored`).
3. **Remarks and the instantiation context.** Record and role remarks go through `emitMacroRecordRemark`, which skips Sema's context printing. A real error after a macro invocation in a template therefore keeps its "in instantiation of" note, on the command line and in clangd. Tests:
   - Task 2: the `CTX` prefix of `expression-macro-invocation-record.cpp` and `DiagnosticsTest.MacroRemarkKeepsInstantiationNote`;
   - Task 3: `MacroRecords.SwallowedRemarkTakesItsNotes`, a guard that no such note attaches to an earlier diagnostic.
4. **A status-1 invocation with an old-name token.**
   - The token is proven when it is the location of an AST reference or declaration of ANY entity, a resolved quote token, or an agreeing K3 record. Otherwise renaming refuses with the location; it never silently leaves the token stale.
   - Tests in Task 6: `RenameTest.MacroInvocationLocatedErrorRefusesUnrecordedToken` and `RenameTest.MacroInvocationLocatedErrorDeclProvesToken`.
   - Replay: the `sql!` table refusal (Task 11), and `example-grammar`'s `rename-user-code`, which stays at 4 edits.
5. **Truncation.**
   - An invocation with 4097 references emits 4096 and `truncated=1`. Task 4: `expression-macro-refers-to.cpp`, `TRUNC` prefix.
   - clangd then refuses a rename for an unrecorded old-name token of that invocation, even with status 0. Task 6: `RenameTest.MacroInvocationTruncatedRefuses`.

---

## File structure

```
clang/include/clang/Basic/DiagnosticGroups.td      MacroRecord group (Task 1)
clang/include/clang/Basic/DiagnosticSemaKinds.td   4 new remarks, completion snippet=%5 (Task 1)
clang/include/clang/AST/Metafunction.h             MacroRecordKind, getMacroRecordKind, isExpressionMacroRecordDiag, mapRecordRange (Task 1)
clang/lib/AST/ExprConstantMeta.cpp                 classifier + mapRecordRange defs (T1); macro_refers_to (T4); K8 branch (T7); macro_hover (T8); snippet arg (T1, T9)
clang/lib/AST/ExprConstant.cpp                     one MacroRecordDiagnostics buffer with caps (Task 1)
clang/lib/Sema/SemaExpr.cpp                        invocation record, trimMacroRecords, emitMacroRecordRemark (Task 2); record re-emission (Tasks 4, 8); sentinel snippet arg (T1)
libcxx/include/__meta/metafunction_ids.h           __metafn_macro_refers_to, __metafn_macro_hover (Tasks 4, 8)
libcxx/include/__meta/token_locations.h            __refers_to (T4), __note(info) (T7), __hover (T8), __complete snippet (T9)
libcxx/utils/vocabulary_allowlist.txt              -Rmacro-record (Task 1); __refers_to, __hover (Tasks 4, 8)
clang-tools-extra/clangd/Compiler.cpp              -Rmacro-record (Task 3)
clang-tools-extra/clangd/Diagnostics.{h,cpp}       MacroRecordRemark, collector, OrigSrcMgr first, swallowed-note rule (Task 3)
clang-tools-extra/clangd/MacroRecords.{h,cpp}      NEW: MacroRecordTable, macroInvocationExtents (Tasks 3, 5, 6, 8)
clang-tools-extra/clangd/ParsedAST.{h,cpp}         getMacroRecordTable (Task 3)
clang-tools-extra/clangd/CMakeLists.txt            MacroRecords.cpp (Task 3)
clang-tools-extra/clangd/Hover.{h,cpp}             K3 branch, HoverInfo::MacroTexts (Tasks 5, 8)
clang-tools-extra/clangd/XRefs.cpp                 K3 in locateSymbolAt, getDeclAtPositionWithRelations, references, highlights (Task 5)
clang-tools-extra/clangd/refactor/Rename.cpp       macroRenameError, K3 rename, invocation rule, other-file scan (Task 6)
clang-tools-extra/clangd/SemanticHighlighting.cpp  K3 kind (T5); #582 (T10)
clang-tools-extra/clangd/Selection.cpp             #570 (Task 10)
clang-tools-extra/clangd/CodeComplete.cpp, CodeCompletionStrings.{h,cpp}   6-arg remark (T1); snippets (T9)
clang/test/Reflection/expression-macro-invocation-record.cpp   NEW (Task 2)
clang/test/Reflection/expression-macro-refers-to.cpp           NEW (Task 4)
clang/test/Reflection/expression-macro-note-at-declaration.cpp NEW (Task 7)
clang/test/Reflection/expression-macro-hover.cpp               NEW (Task 8)
clang/test/CodeCompletion/cxx29-macro-supplied-completion-snippet.cpp NEW (Task 9)
clang/test/PCH/macro-records.cpp + Inputs/macro-records.h      NEW (Tasks 2, 4, 7, 8)
clang/test/Modules/macro-records.cppm + Inputs/macro-records-use.cpp   NEW (Tasks 2, 4, 8)
libcxx/test/libcxx/meta/token_references.pass.cpp, token_references.verify.cpp, token_hover.pass.cpp   NEW
clang-tools-extra/clangd/unittests/MacroRecordsTests.cpp       NEW (Task 3), plus cases in Diagnostics/Hover/XRefs/Rename/SemanticHighlighting/CodeComplete/Selection tests
clang-tools-extra/clangd/unittests/TestTU.{h,cpp}              useRealLibcxx moved here (Task 2)
cxx26/dev/clangd-replay/{run.lua,init.lua}                     insertTextFormat, REPLAY_SNIPPETS (Task 9)
cxx26/dev/clangd-replay/scenarios/macro-records/                    NEW scenario (Task 5)
cxx26/dev/clangd-replay/scenarios/macro-supplied-completion-plain/  NEW scenario (Task 9)
cxx26/dev/clangd-replay/scenarios/example-tex-plain/                NEW scenario (Task 12)
cxx26/dev/clangd-replay/scenarios/example-sql-rename/               NEW scenario (Task 11)
cxx26/examples/macros/include/{html,sql,qty}.h                 Task 11;  {tr,tex}.h  Task 12
clang/docs/LanguageExtensions.rst, cxx26/examples/macros/README.md  Task 13
```

New tests directly under `clang/test/Reflection/` copy the RUN prefix of `expression-macro-roles-on-failure.cpp`: `%clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only`.

Their headers are:

```cpp
#include <__meta/token_locations.h>
#include <debugging>
using std::meta::token_sequence;
namespace mx = std::meta::__x;
```

Line numbers in CHECK lines use `[[# @LINE - k]]`.

---

### Task 1: Record transport (no behaviour change)

**Files:**
- Modify: `clang/include/clang/Basic/DiagnosticGroups.td` (after `def MacroRole`)
- Modify: `clang/include/clang/Basic/DiagnosticSemaKinds.td` (after `remark_macro_completion`, about line 3304 today)
- Modify: `clang/include/clang/AST/Metafunction.h`
- Modify: `clang/lib/AST/ExprConstantMeta.cpp`:
  - new definitions;
  - `macro_complete` and `diagnoseMacroCompletionLimit` stream `0u` as `%5`.
- Modify: `clang/lib/Frontend/TextDiagnostic.cpp` (`TextDiagnostic::emitDiagnosticLoc`: the range-info loop; see Deviations).
- Modify: `clang/lib/AST/ExprConstant.cpp`:
  - the metafunction-call `Diagnoser` lambda;
  - `EvalInfo` buffers;
  - the `FlushMacroLocatedDiagnostics` scope exit in `Expr::EvaluateMacroBody`.
- Modify: `clang/lib/Sema/SemaExpr.cpp` (`Sema::EvaluateMacroExpansion`):
  - the completion-overflow sentinel streams a 6th argument `0u`;
  - record routing uses `getMacroRecordKind`.
- Modify: `clang-tools-extra/clangd/CodeComplete.cpp` (`CompletionDiagnostics::HandleDiagnostic`: accept exactly 6 arguments, the 6th `ak_uint`)
- Modify: `libcxx/utils/vocabulary_allowlist.txt` (`extension-option -Rmacro-record` after `-Rmacro-role`)
- Test:
  - `clang/test/Reflection/expression-macro-computed-strings.cpp`;
  - `clang/test/Reflection/expression-macro-invocation-record.cpp` (created here with the flag check only; Task 2 fills it).

**Interfaces:**
- Produces (in `clang/include/clang/AST/Metafunction.h`, namespace `clang`):

  ```cpp
  enum class MacroRecordKind { None, Role, Completion, Invocation, Reference, Hover, Link };
  /// The record kind of a diagnostic ID; None for every other ID.
  MacroRecordKind getMacroRecordKind(unsigned DiagID);
  /// True for every macro record remark: role, completion, invocation,
  /// reference, hover, link. clangd swallows these; the evaluator buffers them.
  bool isExpressionMacroRecordDiag(unsigned DiagID);
  /// Maps the tokens First..Last to one character range in one file:
  /// [begin of First, end of Last). Each end is peeled through
  /// macro-argument expansions level by level (getImmediateSpellingLoc while
  /// isMacroArgExpansion). At every level both ends must be macro-argument
  /// expansions with the same immediate expansion location (one use of one
  /// parameter), or both file locations; the FileID of the macro-argument
  /// SLocEntry is not compared, because updateConsecutiveMacroArgTokens
  /// splits one argument's tokens into several entries (a gap over 50 bytes).
  /// After peeling, both ends must be in the same FileID. Returns
  /// std::nullopt for an invalid, scratch-space or macro-body location, for
  /// ends in different files or arguments, and when Last begins before First.
  /// The end is Lexer::getLocForEndOfToken of Last.
  std::optional<CharSourceRange> mapRecordRange(const SourceManager &SM,
                                                const LangOptions &LangOpts,
                                                SourceLocation First,
                                                SourceLocation Last);
  ```

- Produces (`ExprConstant.cpp`, `EvalInfo`):
  - `SmallVector<PartialDiagnosticAt, 4> MacroRecordDiagnostics;` replaces `MacroRoleDiagnostics` and `MacroCompletionDiagnostics`. It holds every kind in arrival order.
  - `unsigned MacroRecordCounts[7] = {};` is indexed by `MacroRecordKind`.
  - Buffer limits: Completion 129 (unchanged overflow sentinel), Reference 4097, Hover 1025, Link 4097, Role unlimited. Past a limit the `Diagnoser` returns the existing scratch `PartialDiagnostic`, renamed `MacroRecordOverflowDiagnostic`, and nothing is buffered.
- Produces (diagnostic IDs): `remark_macro_invocation`, `remark_macro_reference`, `remark_macro_hover`, `remark_macro_link` in `InGroup<MacroRecord>`, with the texts in Global Constraints. `remark_macro_completion` gains ` snippet=%5`.
- Consumes: nothing new.

- [ ] **Step 1: Write the failing tests.**
  - **Char-range ends.** Create `clang/test/Misc/diag-char-range-info.c` with the RUN line `// RUN: %clang_cc1 -fsyntax-only -Wformat -fdiagnostics-print-source-range-info -fno-caret-diagnostics %s 2>&1 | FileCheck %s` and this code:

    ```c
    int printf(const char *, ...);
    void f(void) {
      printf("ab %dcd\n", 1.0);
      printf("ab %d", 1.0);
    }
    // CHECK: 4:23:{4:23-4:26}{4:14-4:16}: warning: format specifies type 'int' but the argument has type 'double'
    // CHECK: 5:19:{5:19-5:22}{5:14-5:16}: warning: format specifies type 'int' but the argument has type 'double'
    ```

    The RUN line is line 1, so the `printf` calls are lines 4 and 5. Today the char ranges print as `{4:14-4:18}` and `{5:14-5:24}` (probe 2026-12-14, on the same code two lines higher). It is C, because the C++ declaration of `printf` draws no `-Wformat` warning. The `1.0` token range (`3:23-3:26`) is the control and must not move.
  - **Empty char range.** No diagnostic in this slice makes one, so pin it in `clang/unittests/Frontend/TextDiagnosticTest.cpp`. Add `TEST(TextDiagnostic, CharRangeInfo)`: extend the file's `PrintDiag` helper with an optional `ArrayRef<CharSourceRange>`. On `"some\nsource\ncode\n"` with `ShowSourceRanges = true` and `ShowCarets = false`, the char ranges `[1:2, 1:2)` and `[1:2, 1:4)` print `main.cpp:1:2:{1:2-1:2}{1:2-1:4}: warning: message`.
  - In `clang/test/Reflection/expression-macro-computed-strings.cpp`, the `COMPLETE` prefix's `documentation=documentation` check line becomes `... documentation=documentation snippet=0 [-Rmacro-role]` (the remark line ends with its flag name; probe 2026-12-14).
  - Create `expression-macro-invocation-record.cpp` with one RUN line, `%clang ... -fsyntax-only -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=FLAG`, and:

    ```cpp
    // FLAG-NOT: unknown remark option
    // FLAG: remark: macro invocation status=0
    ```

    Task 2 implements the second line. For now, mark the file `// XFAIL: *` and record that the first line fails today with `warning: unknown remark option '-Rmacro-record'`. Check this by running the existing `build-llvm/bin/clang++ -Rmacro-record -fsyntax-only -x c++ /dev/null`, which prints the warning.
- [ ] **Step 2: Run them and see them fail** (`build-llvm/bin/llvm-lit -sv clang/test/Reflection/expression-macro-computed-strings.cpp clang/test/Misc/diag-char-range-info.c`): the `snippet=0` line is missing, and the char-range ends print too far. `ClangUnitTests --gtest_filter='TextDiagnostic.*'` fails on `CharRangeInfo`.
- [ ] **Step 3: Implement.**
  - **`emitDiagnosticLoc`.** Add `TokSize` only when `R.isTokenRange() && ERange.isTokenRange()`. A char range's end is printed as is.
  - **`.td` changes.** Add the group and the four remarks. Change the completion remark text. This is the only `.td` edit of slices 2-4, so check the texts against Global Constraints character by character.
  - **`getMacroRecordKind`.** A `switch` on the IDs, defined in `ExprConstantMeta.cpp` (it already includes `DiagnosticSema.h`). `isExpressionMacroRecordDiag(ID)` is `getMacroRecordKind(ID) != MacroRecordKind::None`.
  - **`mapRecordRange`.** As documented. It has no caller in this task. Tasks 2 and 4 test it through the invocation extent and the reference extent: a token inside `ID(...)`, a range across two arguments (refused), and a range inside one argument whose tokens a long comment splits (accepted).
  - **Allowlist.** Add `extension-option -Rmacro-record` after `extension-option -Rmacro-role`.
  - **`Diagnoser` lambda** (ExprConstant.cpp, in the metafunction call evaluation):
    - Replace the `IsRole`/`IsCompletion` tests by `getMacroRecordKind(DiagID)`.
    - A record kind follows the same in-body / speculative / outside-body routing as roles today: outside a macro body it gives `err_macro_located_outside_body`.
    - It buffers into `MacroRecordDiagnostics` while `MacroRecordCounts[Kind]` is under the limit. Past the limit it returns the overflow scratch diagnostic.
    - Completion keeps its 129 limit, so Sema's 128 cap and sentinel still work.
  - **`FlushMacroLocatedDiagnostics`** appends `MacroLocatedDiagnostics` and then `MacroRecordDiagnostics`. The located items come first, as today.
  - **Sema.** In `Sema::EvaluateMacroExpansion`, the loops that pick roles and completions from the returned diagnostic list now classify each item with `getMacroRecordKind`. The emitted order is unchanged: located items, then roles, then completions.
  - **Completion `%5`.** Add `#include "clang/AST/Metafunction.h"` to `SemaExpr.cpp`. The sentinel `Diag(LParenLoc, diag::remark_macro_completion) << 255u << StringRef() x4` gets a trailing `<< 0u`. `macro_complete` and `diagnoseMacroCompletionLimit` also stream `0u` last.
  - **clangd.** In `CompletionDiagnostics::HandleDiagnostic`, require `Info.getNumArgs() == 6` and `getArgKind(5) == ak_uint`. Read the value into a local that is unused until Task 9.
- [ ] **Step 4: Build and run.** `nice ninja -C build-llvm -j6 clang ClangdTests ClangUnitTests clang-test-depends`, then:
  - `cxx26/dev/testrun.sh check-clang`. The candidates to move are the files `grep -rl -- -fdiagnostics-print-source-range-info clang/test` lists (20 today). For every pin that moves, list the file, the old value and the new value in the task report. Change a pin only if its range is a char range (find the producer: `CharSourceRange::getCharRange`, a fix-it removal range, a format-string range). If a token-range pin moves, the fix is wrong: stop and report.
  - `ClangUnitTests --gtest_filter='TextDiagnostic.*'`.
  - `build-llvm/bin/llvm-lit -sv clang/test/CodeCompletion clang/test/Reflection clang/test/PCH/macro-token-locations.cpp clang/test/Modules/macro-token-locations.cppm`: all pass, the XFAIL is expected.
  - `ClangdTests --gtest_filter='*Macro*:*TokenSequence*:CompletionTest.*'`.
  - libc++ `libcxx/test/libcxx/meta libcxx/test/std/experimental/token-injection` (no header change here; run to prove no behaviour change).
- [ ] **Step 5: Commit** `[clang] Macro record transport: -Rmacro-record remarks, one record buffer, mapRecordRange`, then a separate commit `[clang] -fdiagnostics-print-source-range-info: print a char range's end as is` for the printer fix with its tests and any moved pins. The separate commit keeps it ready to send upstream.

### Task 2: The invocation record

**Files:**
- Modify: `clang/lib/Sema/SemaExpr.cpp`:
  - `Sema::EvaluateMacroExpansion`: the role and completion re-emission goes through the new helper;
  - new static helpers `trimMacroRecords`, `emitMacroRecordRemark` and `emitMacroInvocationRecord`;
  - the comment in `BuildExpressionMacroExpansion` ("nothing that uses it is checked", about line 8644 today).
- Modify: `clang-tools-extra/clangd/unittests/TestTU.h`, `TestTU.cpp`: move `useRealLibcxx(TestTU &)` here, beside `withReflectionOperator`. Delete the file-local copies in `SemanticHighlightingTests.cpp` and `CodeCompleteTests.cpp`, which sit in anonymous namespaces. If the two copies differ, keep the `SemanticHighlightingTests.cpp` one and check that `CompletionTest.*` still passes. Tasks 3, 5, 6 and 8 use it from `TestTU.h`.
- Create: `clang/test/PCH/macro-records.cpp`, `clang/test/PCH/Inputs/macro-records.h`, `clang/test/Modules/macro-records.cppm`, `clang/test/Modules/Inputs/macro-records-use.cpp`.
- Test:
  - `clang/test/Reflection/expression-macro-invocation-record.cpp` (remove the XFAIL);
  - `clang-tools-extra/clangd/unittests/DiagnosticsTests.cpp` (`DiagnosticsTest.MacroRemarkKeepsInstantiationNote`; this clangd test rides in this commit).

**Interfaces:**
- Produces (static in `SemaExpr.cpp`):

  ```cpp
  /// Drops references past 4096, hovers past 1024 or past 256 KiB of text,
  /// links past 4096, from Diags in place; returns true when it dropped any.
  static bool trimMacroRecords(SmallVectorImpl<PartialDiagnosticAt> &Diags);
  /// Emits a macro record remark (role, completion, invocation, reference,
  /// hover, link) through DiagnosticsEngine::Report, bypassing
  /// Sema::EmitDiagnostic and its PrintContextStack. In a SFINAE context it
  /// uses S.Diag(Loc, PD), so the trap suppresses it as today.
  static void emitMacroRecordRemark(Sema &S, SourceLocation Loc,
                                    const PartialDiagnostic &PD);
  /// Emits remark_macro_invocation at Fn's name with the mapped extent,
  /// through emitMacroRecordRemark. Does nothing when mapRecordRange refuses
  /// the extent.
  static void emitMacroInvocationRecord(Sema &S, Expr *Fn,
                                        SourceLocation RParenLoc,
                                        unsigned Status, uint64_t Expansion,
                                        bool Truncated);
  ```

- Produces (observable): one `remark_macro_invocation` per evaluated expansion, on every path after `ConvertArgumentsForCall` succeeds:
  - status 0: success;
  - status 1: the located-error branch with `Result.isTokenSequence()`;
  - status 2: every other failure path, including located errors whose body did not return;
  - status 3: the deferred path.

  Depth-exceeded and argument-conversion failures emit no record: clangd treats them as unproven.

- [ ] **Step 1: Write the failing test.** Replace the body of `expression-macro-invocation-record.cpp` with the RUN lines and code below.

  The RUN lines:

  ```
  // RUN: not %clang <prefix> -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro invocation'
  // RUN: not %clang <prefix> -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=FLAG
  // RUN: not %clang <prefix> %s 2>&1 | FileCheck %s --check-prefix=OFF --implicit-check-not='remark:'
  // RUN: not %clang <prefix> -DCTX -Rmacro-role -Rmacro-record -fno-caret-diagnostics %s 2>&1 | FileCheck %s --check-prefix=CTX
  ```

  The code, with its checks. Columns are 1-based; the extents end one column past the `)`. The file has two sections: `#ifdef CTX` and `#else`.

  ```cpp
  #ifdef CTX
  __macro roled(token_sequence ts) {
    (void)std::meta::expand_at_instantiation();
    (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
    return ^^{ 1 };
  }
  template <class T> int ctxf() { int r = roled!(t); return T::missing + r; }
  int k = ctxf<int>();
  // CTX: remark: macro invocation status=3
  // CTX: remark: macro role
  // CTX: remark: macro invocation status=0
  // CTX: error: type 'int' cannot be used prior to '::' because it has no members
  // CTX-NEXT: note: in instantiation of function template specialization 'ctxf<int>' requested here
  #else
  __macro ok(token_sequence ts) { return ^^{ 1 }; }
  int a = ok!(x y);
  // CHECK: [[# @LINE - 1]]:9:{[[# @LINE - 1]]:9-[[# @LINE - 1]]:17}: remark: macro invocation status=0 expansion=[[#]] truncated=0 [-Rmacro-record]

  __macro bad(token_sequence ts) { (void)mx::__error(ts[0], "bad"); return ^^{ 2 }; }
  int b = bad!(q);
  // CHECK: error: bad
  // CHECK: [[# @LINE - 2]]:9:{[[# @LINE - 2]]:9-[[# @LINE - 2]]:16}: remark: macro invocation status=1
  // OFF: error: bad

  __macro declined(token_sequence ts) { std::constexpr_error_str("tag", "declined"); return ^^{ 0 }; }
  int c = declined!(q);
  // CHECK: [[# @LINE - 1]]:9:{{.*}}: remark: macro invocation status=2

  #define ID(x) (x)
  int d = ID(ok!(w));
  // CHECK: [[# @LINE - 1]]:12:{[[# @LINE - 1]]:12-[[# @LINE - 1]]:18}: remark: macro invocation status=0
  int e = ID(ok!(w) + ok!(v));
  // CHECK: [[# @LINE - 1]]:12:{[[# @LINE - 1]]:12-[[# @LINE - 1]]:18}: remark: macro invocation status=0
  // CHECK: [[# @LINE - 2]]:21:{[[# @LINE - 2]]:21-[[# @LINE - 2]]:27}: remark: macro invocation status=0

  __macro mk(token_sequence n) { return ^^{ int \(n) = 1; }; }
  mk!(zz);
  // CHECK: [[# @LINE - 1]]:1:{[[# @LINE - 1]]:1-[[# @LINE - 1]]:8}: remark: macro invocation status=0

  // Keep this block last. pick<1> and pick<2> are instantiated at the end of
  // the file, so an invocation written after it would be evaluated before them.
  __macro dep(int n, token_sequence ts) {
    (void)std::meta::expand_at_instantiation();
    if (is_constant_expression(n) && extract<int>(constant_of(n)) == 2)
      (void)mx::__error(ts[0], "two refused");
    return ^^{ 1 };
  }
  template <int N> int pick() { return dep!(N, tok); }
  // CHECK: [[# @LINE - 1]]:38:{{.*}}: remark: macro invocation status=3 expansion=[[#E3:]]
  int i = pick<1>();
  int j = pick<2>();
  // CHECK: [[# @LINE - 4]]:38:{{.*}}: remark: macro invocation status=0 expansion=[[#E3 + 1]]
  // CHECK: error: two refused
  // CHECK: [[# @LINE - 6]]:38:{{.*}}: remark: macro invocation status=1 expansion=[[#E3 + 2]]
  // FLAG: remark: macro invocation status=0
  #endif
  ```

  - The `dep`/`pick` pair is the "two expansions disagree, one failed" case for this kind. The probe 2026-12-14 confirmed the two instantiations evaluate separately, after everything else in the file (expansions 2 and 3 after the deferred 1). The review probe showed an invocation written after `int j = pick<2>();` takes the id before the instantiations, hence "keep this block last".
  - Before trusting `[[#E3 + 1]]` and the column 38, verify both against the output of a probe build.
  - The `ID(...)` lines are the pp-macro-argument case of `mapRecordRange`. `mk!(zz);` is a declaration invocation at column 1.
  - `CTX` is the instantiation-note test. It is red today: with `-Rmacro-role`, the "in instantiation of" note follows the role remark, not the error (probe 2026-12-14). It also fails today on the missing invocation records. `CTX-NEXT` is the line that proves `emitMacroRecordRemark`.
  - **`DiagnosticsTest.MacroRemarkKeepsInstantiationNote`** (clangd, which always passes `-Rmacro-role`). It uses the `CTX` code with `@@` for `^^` (`withReflectionOperator`) and `useRealLibcxx(TU)`. The diagnostic `type 'int' cannot be used prior to '::' because it has no members` has a note whose message starts with `in instantiation of function template specialization 'ctxf<int>'`. It is red today: the role remark takes the note, and clangd drops both.
- [ ] **Step 2: Run it and see it fail** (no invocation remark yet).
- [ ] **Step 3: Implement** in `Sema::EvaluateMacroExpansion`, using the `MacroRoleExpansionID` already allocated per call.
  - Compute the status per the Interfaces list.
  - Call `trimMacroRecords` on the returned diagnostic list before re-emitting. Its result is the `Truncated` flag. In this task it never fires: no reference or hover emitter exists yet.
  - Call `emitMacroInvocationRecord` as the last emission of each path, after the completion candidates.
  - On the deferred path, emit status 3 before `return true`.
  - Extent: `mapRecordRange(SM, getLangOpts(), Fn->getExprLoc(), RParenLoc)`. Built as `PDiag(diag::remark_macro_invocation) << Status << Expansion << unsigned(Truncated) << *Range` and emitted with `emitMacroRecordRemark(S, Range->getBegin(), PD)`.
  - **`emitMacroRecordRemark`** as in Global Constraints. Route the existing role re-emission (`Diag(PD.first, PD.second) << MacroRoleExpansionID`, both paths) and the completion re-emission and sentinel through it: copy the `PartialDiagnostic`, stream the expansion id into the copy, then call the helper.
  - **The "in expansion of" note.** `BuildExpressionMacroExpansion` adds `note_macro_expanded_here` after a failed parse. The parser's error comes after the record, so the note attaches to it as today. When the parse reports nothing and the result only `containsErrors()`, the note follows the last remark. Without `-Rmacro-record` it is then dropped with the ignored remark, as DiagnosticsEngine drops notes after an ignored diagnostic, and clangd swallows it (Task 3). Today in that case it follows whatever diagnostic came last, which is not this invocation's. Accept this. A probe on 2026-12-14 (an expansion naming a variable whose initializer failed) produced no such note, so there is no test.
  - Fix the `BuildExpressionMacroExpansion` comment ("nothing that uses it is checked"): add the caveat from `LanguageExtensions.rst`, that a constraint containing an untyped recovery is unsatisfied and its `static_assert` fails with the "depends on a previously diagnosed expression" note.
- [ ] **Step 4: PCH and module variants.**
  - `Inputs/macro-records.h` defines `__macro rec(token_sequence ts) { return ^^{ 1 }; }`. Tasks 4, 7 and 8 add their macros to this header. The header evaluates nothing.
  - **One case per RUN.** `macro-records.cpp` builds the PCH once. Each case then has its own RUN, `-include-pch %t.pch -Rmacro-record -DCASE_<KIND>`, and its own `#ifdef CASE_<KIND>` section holding exactly one invocation, so every case pins `expansion=1`.
  - This task adds `CASE_INVOCATION`: `int r = rec!(t);` checks `remark: macro invocation status=0 expansion=1 truncated=0`. Tasks 4, 7 and 8 add `CASE_REFERENCE`, `CASE_NOTE` and `CASE_HOVER`.
  - The module variant exports the same macros from `export module MacroRecords;` in `macro-records.cppm`. `Inputs/macro-records-use.cpp` imports it, has the same `#ifdef` sections, and gets one RUN per case. Copy the RUN lines of `clang/test/Modules/macro-token-locations.cppm`, with `-fmodule-name=MacroRecords`.
- [ ] **Step 5: Build and run.** `nice ninja -C build-llvm -j6 clang ClangdTests`, then `llvm-lit -sv` on the new tests plus `clang/test/Reflection clang/test/PCH clang/test/Modules/macro-token-locations.cppm clang/test/CodeCompletion`, and `ClangdTests --gtest_filter='DiagnosticsTest.*:SemanticHighlighting.*:CompletionTest.*'`.
- [ ] **Step 6: Commit** `[clang] Macro invocation record: status, expansion id and extent of every evaluated invocation`.

### Task 3: clangd record table, the SourceManager filter, swallowed notes

**Files:**
- Create: `clang-tools-extra/clangd/MacroRecords.h`, `MacroRecords.cpp` (add to `CMakeLists.txt` beside `QuoteToken.cpp`).
- Modify:
  - `clang-tools-extra/clangd/Compiler.cpp` (`buildCompilerInvocation`: insert `-Rmacro-record` beside `-Rmacro-role`);
  - `Diagnostics.h`, `Diagnostics.cpp` (`StoreDiags::HandleDiagnostic`);
  - `ParsedAST.h`, `ParsedAST.cpp` (`ParsedAST::build`, a new member and accessor).
- Create: `clang-tools-extra/clangd/unittests/MacroRecordsTests.cpp` (add to the unittests `CMakeLists.txt`).

**Interfaces:**
- Produces (`Diagnostics.h`):

  ```cpp
  /// A record remark of an expression-macro expansion (-Rmacro-record).
  struct MacroRecordRemark {
    enum class Kind { Invocation, Reference, Hover }; // slice 3 adds Link
    Kind K;
    CharSourceRange Extent;            // the remark's first range
    uint64_t Expansion;
    uint64_t Sequence;                 // arrival order
    unsigned Status = 0;               // Invocation
    bool Truncated = false;            // Invocation
    const NamedDecl *Entity = nullptr; // Reference
    bool RenameThrough = false;        // Reference
    std::string Text;                  // Hover
  };
  // StoreDiags:
  void setMacroRecordCollector(std::vector<MacroRecordRemark> *Collector);
  ```

- Produces (`MacroRecords.h`, namespace `clang::clangd`):

  ```cpp
  class MacroRecordTable {
  public:
    struct Extent { unsigned Begin, End; };     // main-file offsets, [Begin, End)
    struct Invocation {
      Extent Range;
      llvm::SmallVector<unsigned, 2> Statuses;  // one per expansion, by expansion id
      std::vector<unsigned> Expansions;         // the expansion ids, parallel to Statuses (slice 3 groups K4 by them)
      bool Truncated = false;                   // any expansion truncated
    };
    struct Reference { Extent Range; const NamedDecl *Entity; bool RenameThrough; };

    static MacroRecordTable build(const SourceManager &SM,
                                  llvm::ArrayRef<MacroRecordRemark> Remarks);
    /// True when a reference or hover record covers Loc (agreeing or not).
    bool contains(SourceLocation Loc, const SourceManager &SM) const;
    /// The innermost reference at Loc; std::nullopt when none, or when the
    /// expansions recording that extent name different entities.
    std::optional<Reference> entity(SourceLocation Loc, const SourceManager &SM) const;
    /// True when reference records at Loc disagree on the entity.
    bool referencesDisagree(SourceLocation Loc, const SourceManager &SM) const;
    /// Every agreeing reference whose canonical entity is D's canonical decl.
    llvm::SmallVector<Reference, 4> refsTo(const NamedDecl *D) const;
    /// Hover texts covering Loc, innermost extent first; an extent whose
    /// expansions recorded different texts contributes nothing.
    std::vector<std::string> hoverTexts(SourceLocation Loc, const SourceManager &SM) const;
    llvm::ArrayRef<Invocation> invocations() const;
    /// The invocation whose extent begins at HeadOffset (its macro name).
    const Invocation *invocationAt(unsigned HeadOffset) const;
    struct Unproven { unsigned Offset; std::string Reason; };
    /// Old-name identifier tokens inside invocation extents (Spelled is the
    /// main file's spelled tokens) that Proven(offset) does not prove and the
    /// invocation's records do not prove (Task 6's rule), in file order.
    std::vector<Unproven> unprovenOccurrences(
        llvm::StringRef Name, llvm::ArrayRef<syntax::Token> Spelled,
        const SourceManager &SM,
        llvm::function_ref<bool(unsigned Offset)> Proven) const;
    // Slice 3 adds: std::optional<Extent> link(SourceLocation, const SourceManager &) const;
    //               llvm::SmallVector<Extent, 4> linkGroup(SourceLocation, const SourceManager &) const;
  };
  /// [Begin, End) offsets of every `ident ! (`, `ident ! [`, `ident ! {` and
  /// `ident ! < ... > (` in Toks, balanced on () [] {} (and <> before the
  /// call bracket, counting `>>` as two). The head must be tok::identifier or
  /// tok::raw_identifier: keywords (return, co_return, sizeof, ...) are never
  /// heads, and neither is the identifier right after `# define` (the name
  /// being defined: `#define NEG !(x)` has no head). An unbalanced invocation
  /// extends to the last token.
  std::vector<std::pair<unsigned, unsigned>>
  macroInvocationExtents(llvm::ArrayRef<syntax::Token> Toks, const SourceManager &SM);
  ```

  - `unprovenOccurrences` is declared here and implemented in Task 6. In this task its body returns `{}`, with a `// Task 6` note in the commit message only.
  - `ParsedAST::getMacroRecordTable() const` returns `const MacroRecordTable &`.
- Consumes: Task 1's IDs and `isExpressionMacroRecordDiag`; Task 2's invocation record.

- [ ] **Step 1: Write the failing tests** in `MacroRecordsTests.cpp`. Use `useRealLibcxx(TU)` and `withReflectionOperator`, both from `TestTU.h` (Task 2 moved `useRealLibcxx` there).
  - `MacroRecords.InvocationTable`. Code:
    - `__macro ok(token_sequence ts) { return @@{ 1 }; }`
    - `int a = $a[[ok!(x)]];`
    - `int b = $b[[bad!(y)]]; // error-ok`, where `bad` reports `mx::__error` and returns

    Expect two invocations: `a`'s `Range` equals the annotated range's offsets with `Statuses == {0}`, and `b`'s has `Statuses == {1}`.
  - `MacroRecords.InvocationsDisagree`: the `dep`/`pick` code of Task 2. The invocation at `dep` has `Statuses == {3, 0, 1}` (deferred, then the two instantiations) and three distinct, increasing `Expansions` that equal the ids printed by Task 2's `-Rmacro-record` run.
  - `MacroRecords.PreambleRecordsLost`:
    - `TU.AdditionalFiles["inc.h"]` holds `ok` and `int h = ok!(z);`; the main file includes it and adds `int m = $m[[ok!(w)]];`.
    - Expect `invocations().size() == 1` (the main file's only).
    - Build it a second time with `int first_decl;` before the `#include`, so the header is parsed with the main file, not in the preamble. Expect `invocations().size() == 1` again. A header's records never reach the table: in the preamble they are never re-evaluated, after it the main-file filter drops them. (The first build alone cannot show this, because the filter drops header records either way.)
    - Expect `AST.getDiagnostics()` to contain no diagnostic whose message starts with `macro `.
    - Must-contain partner: add `int w = undeclared_name; // error-ok` and expect exactly one diagnostic, with message `use of undeclared identifier 'undeclared_name'`.
  - `MacroRecords.ImplicitModuleRecordsIgnored`:
    - Copy `TEST(Modules, Diagnostic)`'s setup: `OverlayRealFileSystemForModules`, `-fmodules`, `-fimplicit-modules`, a module map.
    - The module header defines `ok` and invokes it at namespace scope with a role (`mx::__role(ts[0], type)`).
    - The main file imports it (`#include "modular.h"`) and invokes `ok!(w)` once.
    - Expect `getMacroRoleTable().Records.size()` to be exactly the main file's one role, `invocations().size() == 1`, and no crash.
    - Red today for roles: the role from the module build is recorded first, with a location in another SourceManager.
    - If the test passes before the fix (a foreign location may decode as a non-main-file one and be filtered later), assert on the collected vector before any main-file filter instead. Show it red before Step 3.
  - `MacroRecords.SwallowedRemarkTakesItsNotes`. Code:
    - `#warning first` (a real warning);
    - then a template whose instantiation evaluates a macro that records a role and reports no error (`template <class T> int f() { return roled!(t); } int x = f<int>();`, the macro calling `expand_at_instantiation()`).

    Expect the `#warning` diagnostic to have no note whose message starts with `in instantiation of`. Before Task 2 that note attached to it. After Task 2 (`emitMacroRecordRemark`) it passes already: it is a guard, and the commit message says so. `SwallowNotes` (Step 3) mirrors DiagnosticsEngine, which drops the notes that follow an ignored remark.
  - `MacroRecords.ExtentsScan`: `macroInvocationExtents` over `syntax::tokenize` of:

    ```
    int a = f!(x (y) z); int b = g!<n<1>>(q); return !(count); h![k]; m!{ }; t!(open
    ```

    It gives five extents: `f!(...)`, `g!<...>(q)`, `h![k]`, `m!{ }`, `t!(open` to the end. It gives none at `return !(count)`.
    A second input, `#define NEG !(x)` and `#define CALL ignore!(target)` on two lines, gives one extent, `ignore!(target)`. `NEG` is the name a `#define` defines, so it is never a head.
- [ ] **Step 2: Run them and see them fail** (table empty, role from the module recorded; the `#warning` guard passes).
- [ ] **Step 3: Implement.**
  - **`StoreDiags::HandleDiagnostic`.**
    - First, if `OrigSrcMgr` is set and `Info` has a different SourceManager, log and return, as today but moved above the role and completion checks.
    - Then, if `isExpressionMacroRecordDiag(Info.getID())`:
      - collect when the matching collector is set, and validate the argument kinds as the role branch does (invocation: 3 `ak_uint`; reference: `ak_nameddecl`, `ak_uint`, `ak_uint`; hover: `ak_std_string`, `ak_uint`), requiring at least one range;
      - set `SwallowNotes = true`;
      - return.
    - Completion and link remarks return without collecting.
    - A `Note`-level diagnostic while `SwallowNotes` is set is dropped. Any other non-note diagnostic clears the flag. Reset it in `BeginSourceFile`.
  - **Collector.** `setMacroRecordCollector` beside `setMacroRoleCollector`. `ParsedAST::build` sets it on `ASTDiags` and calls `MacroRecordTable::build(Clang->getSourceManager(), Records)`, keyed by main-file offsets. A record whose extent is not in the main file is dropped there.
  - **`build`.**
    - It groups invocation records by extent.
    - It groups reference records by extent, with the entity agreement computed on `getCanonicalDecl()`.
    - It groups hover records by extent, with each expansion's text list kept in arrival order.
  - **`macroInvocationExtents`.** As documented. `syntax::tokenize` already gives keywords their `kw_` kinds (verified 2026-12-14 in `clang/lib/Tooling/Syntax/Tokens.cpp`, `tokenize`'s `AddToken`).
- [ ] **Step 4: Run** `ClangdTests --gtest_filter='MacroRecords.*:Modules.*:DiagnosticsTest.*:SemanticHighlighting.*'` and `llvm-lit -sv clang-tools-extra/clangd/test`.
- [ ] **Step 5: Commit** `[clangd] Macro record table; records and roles from another SourceManager ignored; a swallowed remark keeps its notes`.

### Task 4: K3 `__refers_to` in the compiler

**Files:**
- Modify: `libcxx/include/__meta/metafunction_ids.h` (append `__metafn_macro_refers_to`), `libcxx/include/__meta/token_locations.h` (after `__role`), `libcxx/utils/vocabulary_allowlist.txt`.
- Modify: `clang/lib/AST/ExprConstantMeta.cpp`:
  - new `getReflectedNamedDecl` and `macro_refers_to`;
  - table entry `{ Metafunction::MFRK_bool, 3, 4, macro_refers_to }` appended after `macro_recover`'s.
- Modify: `clang/lib/Sema/SemaExpr.cpp`: in `Sema::EvaluateMacroExpansion`, re-emit references with the expansion id on the paths that deliver roles; `trimMacroRecords` caps references.
- Test:
  - Create `clang/test/Reflection/expression-macro-refers-to.cpp`, `libcxx/test/libcxx/meta/token_references.pass.cpp`, `libcxx/test/libcxx/meta/token_references.verify.cpp`.
  - Extend `clang/test/PCH/macro-records.cpp` (+ its input) and `clang/test/Modules/macro-records.cppm` (+ its use file).

**Interfaces:**
- Produces (`token_locations.h`, `std::meta::__x`):

  ```cpp
  // The token (or the tokens __first..__last) means the entity __entity
  // designates. Returns false, recording nothing, when the reflection has no
  // declaration or the tokens have no single file extent.
  consteval bool __refers_to(token __where, info __entity, bool __rename_through = false);
  consteval bool __refers_to(token __first, token __last, info __entity, bool __rename_through = false);
  ```

  These pass `(__where, __entity, __rename_through)` or `(__first, __last, __entity, __rename_through)` to `__metafunction(__detail::__metafn_macro_refers_to, ...)`.
- Produces (`ExprConstantMeta.cpp`):

  ```cpp
  /// The NamedDecl a reflection designates, following source_location_of's
  /// switch: a declaration, a template, a namespace (not the global one), a
  /// parameter, a type with a declaration (findTypeDecl). nullptr otherwise.
  static const NamedDecl *getReflectedNamedDecl(const APValue &R);
  ```

  Task 7 reuses it.
- Produces (observable): `remark: macro reference entity='<qualified>' rename=<0|1> expansion=<E>`, with the token extent as range, delivered as roles are.

- [ ] **Step 1: Write the failing tests.** `expression-macro-refers-to.cpp` has three RUN lines and three sections:

  ```
  // RUN: %clang <prefix> -DVERIFY -Xclang -verify %s
  // RUN: not %clang <prefix> -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro reference'
  // RUN: %clang <prefix> -DTRUNC -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=TRUNC --implicit-check-not='remark: macro reference'
  ```

  - The `namespace lib` line comes first and is shared. Then `#if defined(VERIFY)` holds only the outside-body case, `#elif defined(TRUNC)` only the `TRUNC` case, and `#else` everything else.
  - Only the `#else` section has errors (the delivery and `dep`/`pick` cases), so only its RUN uses `not`. The `TRUNC` compile has no error.
  - The `-verify` RUN sees no instantiation note, because the `dep`/`pick` error is not in its section.

  The code of the `#else` section:

  ```cpp
  namespace lib { int target = 1; struct widget {}; template <class T> struct box {}; namespace inner {} }
  __macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], ^^lib::target); return ^^{ 0 }; }
  int r1 = ref!(target);
  // CHECK: [[# @LINE - 1]]:15:{[[# @LINE - 1]]:15-[[# @LINE - 1]]:21}: remark: macro reference entity='lib::target' rename=0 expansion=[[#R1:]] [-Rmacro-record]
  // CHECK: remark: macro invocation status=0 expansion=[[#R1]] truncated=0
  __macro ref_range(token_sequence ts) { (void)mx::__refers_to(ts[0], ts[1], ^^lib::widget, true); return ^^{ 0 }; }
  int r2 = ref_range!(target other);
  // CHECK: [[# @LINE - 1]]:21:{[[# @LINE - 1]]:21-[[# @LINE - 1]]:33}: remark: macro reference entity='lib::widget' rename=1
  ```

  Then add these cases, each with its exact CHECK line:
  - **Kinds** (`kinds!(t)` returns `^^{ N }` where N counts the `true` results, checked by `static_assert(kinds!(t) == 4)`):
    - record and return `true`: `^^lib::box` (`entity='lib::box'`), `^^lib::inner` (`entity='lib::inner'`), `parameters_of(^^f)[0]` for `void f(int p);` (`entity='p' rename=0`, the printed form a build gives: a parameter prints unqualified), and `^^lib::target`;
    - record nothing and return `false`: `^^int`, `^^::`, `std::meta::reflect_constant(3)`.
  - **Delivery** (K2): `__refers_to` then `__error` with the body returning gives the reference, the error and `status=1`. The `no_return` pattern of `expression-macro-roles-on-failure.cpp` gives no reference, the error and `status=2`.
  - **Two expansions disagree, one failed:** the `dep`/`pick` pattern of Task 2. `N == 2` refers to `lib::widget` and reports an error; otherwise it refers to `lib::target`. Two reference remarks share one extent with different entities.
  - **pp macro argument:** `int r3 = ID(ref!(target));` puts the extent on the spelled `target`.
  - **Refused extent:** `#define PAIR(a, b) ref_range!(a b)` with `static_assert(PAIR(target, other) == 0);`. The ends are in different arguments, so there is no reference remark and no invocation remark (the invocation is in a macro body).
  - **Pp macro argument split by a comment:** `int r4 = ID(ref_range!(target /* a comment of more than fifty characters, so the run splits */ other));` gives one reference from `target` to the end of `other`. `updateConsecutiveMacroArgTokens` puts the two tokens in different SLocEntries; `mapRecordRange` accepts them (same immediate expansion location).
  - **Outside a body** (the `VERIFY` section). The probe 2026-12-14 with `__role` shows three diagnostics, so:

    ```cpp
    constexpr auto q = ^^{ zz };
    static_assert(mx::__refers_to(q[0], ^^lib::target)); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{in call to}}
    // expected-error@* {{located macro diagnostics are only valid in an expression-macro body}}
    ```
  - **`TRUNC`:** a macro loops `for (int i = 0; i != 4097; ++i) (void)mx::__refers_to(ts[0], ^^lib::target);` on `int big = many!(target);`. Check `TRUNC-COUNT-4096: remark: macro reference entity='lib::target'` and `TRUNC: remark: macro invocation status=0 expansion=[[#]] truncated=1`.

  libc++ tests:
  - `token_references.pass.cpp`: the return values of the kinds case.
  - `token_references.verify.cpp`: the outside-body case, with the same three expectations.

  PCH and module variants:
  - The header and the module export `namespace hdr { inline int thing = 0; }` and `__macro refer(token_sequence ts) { (void)mx::__refers_to(ts[0], ^^hdr::thing, true); return ^^{ 1 }; }`.
  - A new `CASE_REFERENCE` section and RUN in each (Task 2's layout): `int r = refer!(thing);` checks `remark: macro reference entity='hdr::thing' rename=1 expansion=1`, then `remark: macro invocation status=0 expansion=1`.
- [ ] **Step 2: Build libc++ test deps and clang; run the tests and see them fail** (no `__refers_to`).
- [ ] **Step 3: Implement.**
  - `macro_refers_to` reads the token(s) with `getSingleToken` and passes their raw locations straight to `mapRecordRange`, with no `MapLocation` pre-peel as in `macro_token_role`; if that refuses, `Result = false`. (Amended by a controller ruling at Task 4: peeling each end separately first would hide ends that lie in different preprocessor macro arguments, so the `PAIR` refused-extent case would record; `mapRecordRange` peels both ends level by level and refuses there.)
  - It evaluates the `info` argument, calls `getReflectedNamedDecl`, and on `nullptr` sets `Result = false`.
  - Otherwise: `PartialDiagnostic &PD = Diagnoser(Range->getBegin(), diag::remark_macro_reference); PD << ND << unsigned(RenameThrough); PD << *Range; Result = true`.
  - In Sema, references are re-emitted beside roles (same two paths) through `emitMacroRecordRemark`, with `MacroRoleExpansionID` streamed into the copy.
- [ ] **Step 4: Run** `llvm-lit -sv clang/test/Reflection clang/test/PCH clang/test/Modules/macro-records.cppm clang/test/CodeCompletion`, and libc++ `libcxx/test/libcxx/meta libcxx/test/std/experimental/token-injection`.
- [ ] **Step 5: Commit** `[clang] K3: __refers_to records a token's entity as a macro reference remark`. The libc++ header and test changes ride in this commit, as in slice 1.

### Task 5: K3 in clangd: hover, definition, references, highlight, colour

**Files:**
- Modify:
  - `clang-tools-extra/clangd/Hover.cpp` (`getHover`: a branch before the quote branch);
  - `XRefs.cpp` (`locateSymbolAt`, `getDeclAtPositionWithRelations`, `findReferences`, `findDocumentHighlights`: a branch before the quote branch in each);
  - `SemanticHighlighting.cpp` (after the role application);
  - `MacroRecords.cpp` (`entity`, `referencesDisagree`, `refsTo`, `contains`).
- Create: `cxx26/dev/clangd-replay/scenarios/macro-records/{t.cpp,flags,steps.json,expect}` (copy `flags` from `macro-supplied-completion`).
- Test: `HoverTests.cpp`, `XRefsTests.cpp`, `SemanticHighlightingTests.cpp`, `MacroRecordsTests.cpp`.

**Interfaces:**
- Consumes: Task 3's table; Task 4's remarks.
- Produces the precedence rules slices 3 and 4 extend:
  - highlighting: role, then `kindForDecl(entity)` for a single-token reference, then AST;
  - navigation, highlight and references: K3 entity, then the AST (slice 3 puts K4 first);
  - hover: the K3 entity's block, with K9 texts after it (Task 8).

- [ ] **Step 1: Write the failing tests.** Shared code (`withReflectionOperator`, `useRealLibcxx`):

  ```cpp
  namespace lib { int target = 1; struct widget {}; }
  __macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target); return @@{ 0 }; }
  __macro ref_bad(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::widget); (void)mx::__error(ts[0], "bad"); return @@{ 0 }; }
  int a = ref!($ok[[tar^get]]);
  int b = ref_bad!($bad[[wid^get]]); // error-ok
  ```

  - `Hover.MacroReference`: at `ok`, `HI->Name == "target"`, `HI->Kind == index::SymbolKind::Variable`, `HI->NamespaceScope == "lib::"`. At `bad` (status 1), `HI->Name == "widget"`.
  - `Hover.MacroReferenceDisagree`: the `dep`/`pick` code. Hover at `tok` gives `std::nullopt`, and so does `locateSymbolAt`.
  - `TokenSequenceNavigation.MacroReferenceDefinition`: `locateSymbolAt` at `ok` gives one result at `lib::target`'s name.
  - `TokenSequenceNavigation.MacroReferenceReferences`: `findReferences` at `lib::target`'s declaration lists the declaration and `ok`'s range. No K3 branch fires at the declaration, so this proves the AST path merges `refsTo`.
  - `TokenSequenceNavigation.MacroReferenceHighlights`: `findDocumentHighlights` at `ok` gives the same two ranges.
  - `SemanticHighlighting.MacroReferenceKind`:
    - `ok` is `Variable`;
    - a token with a reference to `lib::widget` and a role `field` is `Field` (role wins);
    - a two-token reference gives neither token a kind from K3;
    - in the `dep`/`pick` disagreement, `tok` gets no kind from K3.
  - `MacroRecords.PreambleRecordsLost`: extend it with a reference in `inc.h`. `refsTo(lib::target)` holds only the main file's references.

  Replay `macro-records`. Its `t.cpp` starts with exactly these six lines:

  ```cpp
  #include <__meta/token_locations.h>
  namespace mx = std::meta::__x;
  using std::meta::token_sequence;
  namespace lib { int target = 1; struct widget {}; }
  __macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], ^^lib::target); return ^^{ 0 }; }
  int c = ref!(target);
  ```

  `steps.json` (0-based columns):

  ```json
  [
   {"line": 1, "col": 0, "request": "textDocument/semanticTokens/full", "legend": true, "label": "semantic-tokens", "pre": 4000, "wait": 500},
   {"hover": true, "line": 6, "col": 13, "label": "hover-ref", "pre": 300, "wait": 500},
   {"line": 6, "col": 13, "label": "definition-ref", "pre": 300, "wait": 500, "request": "textDocument/definition"},
   {"line": 1, "col": 0, "diagnostics": "diagnostics", "pre": 300, "wait": 300}
  ]
  ```

  `"legend": true` makes `run.lua` print type names, not indices. Expectations:
  - `hover-ref` at 6:14: `must-contain variable \`target\``, `never-contain NOTHING`;
  - `definition-ref` at 6:14: `must-contain 1 results`, `must-contain 4:21`;
  - `semantic-tokens must-contain 6:14:6:variable`.
  - Add a seventh line `int w = undeclared_name;`. Then `diagnostics must-contain Use of undeclared identifier 'undeclared_name'` with `diagnostics never-contain macro invocation` and `diagnostics never-contain macro reference`: record remarks never reach the editor.
- [ ] **Step 2: Run them and see them fail** (no K3 branch).
- [ ] **Step 3: Implement.**
  - **Each branch** asks `AST.getMacroRecordTable().entity(Loc, SM)` at the cursor first. On a value, it serves the entity as the quote branch serves a resolved quote token: `getHoverContents(Decl, PP, Index, TB)` with `HI->SymRange` set to the record's extent; `getPreferredDecl` + `nameLocation` + `makeLocation`; the AST references of the entity plus `refsTo` ranges, deduplicated by range.
  - **References and highlights from anywhere.** `findReferences` and `findDocumentHighlights` always add `refsTo(target decl)` ranges to the AST path's results, whatever the cursor is on (the declaration, a C++ use, or a record). The K3 branch at the cursor only chooses the target. Rename's main-file edits do the same (Task 6, rule 2).
  - **Disagreement.** If `referencesDisagree` is true, the branch returns no result: it does not fall through to SelectionTree, which would guess.
  - **`getDeclAtPositionWithRelations`** returns `{{Entity, {}}}`.
  - **Highlighting.** For every agreeing single-token reference without a role at that token, set the token's kind to `kindForDecl(Entity, Resolver)`. The record extent is snapped with `macroRoleRange`'s logic.
- [ ] **Step 4: Run** `ClangdTests --gtest_filter='Hover.*:TokenSequenceNavigation.*:SemanticHighlighting.*:MacroRecords.*:FindReferences.*:DocumentHighlights.*'`, the clangd lit dir, and the replay (report the `done` count and the empty FAIL grep).
- [ ] **Step 5: Commit** `[clangd] K3: a macro reference serves hover, definition, references, highlight and its colour`.

### Task 6: K3 rename and the rename rule for macro invocations

**Files:**
- Modify: `clang-tools-extra/clangd/refactor/Rename.cpp`:
  - new `macroRenameError`;
  - `rename()`: a K3 check before `spelledIdentifierTouching`;
  - `renameWithinFile` and `quoteTokenRenameEdits`;
  - `renameOutsideFile`: a new `findMacroInvocationTokenInText` beside `findQuoteTokenInText`.
- Modify: `clang-tools-extra/clangd/MacroRecords.cpp` (`unprovenOccurrences`).
- Test: `RenameTests.cpp` (`RenameTest.*`, `CrossFileRenameTests.*`), replay `macro-records`.

**Interfaces:**
- Produces (`Rename.cpp`, beside `quoteRenameError`):

  ```cpp
  llvm::Error macroRenameError(llvm::StringRef FilePath,
                               const QuoteTokenOccurrence &Occurrence,
                               llvm::StringRef Reason);
  // "Cannot rename symbol: macro invocation would not be updated in file {0} at {1}:{2} ({3})"
  std::optional<QuoteTokenOccurrence>
  findMacroInvocationTokenInText(llvm::StringRef Code, llvm::StringRef Name,
                                 llvm::ArrayRef<Range> Proven,
                                 const LangOptions &LangOpts);
  ```

- **The rule** (slices 3 and 4 extend it; the reasons are exact strings).
  1. **A rename started on a token with an agreeing reference** renames the reference's entity when all of these hold:
     - the record has `rename_through`;
     - it spans one token;
     - the token's spelling equals the entity's name.

     Otherwise it refuses with one of these reasons:
     - `the macro does not rename 'ENTITY' through this token`;
     - `the reference spans several tokens`;
     - `the token's spelling differs from 'NAME'` (ledger R2).

     This check runs before `spelledIdentifierTouching`, so it also covers keyword tokens such as `for`. A token whose reference records disagree refuses with `the records at the token disagree`.
  2. **Renaming entity D** (from anywhere).
     - Every agreeing reference to D that has `rename_through`, spans one token and is spelled like D is edited.
     - With `rename_through` but failing either condition, the rename refuses with the reason of rule 1.
     - Without `rename_through`, it is not edited, and an AST occurrence of D at that token is removed from the edits ("K3 beats an anchor").
  3. **An identifier token spelled like the old name, inside an invocation extent of the main file** (innermost extent decides).
     - It is proven when any of these holds:
       - the spelled token is the location of an AST reference or declaration of ANY decl: a `ReferenceLoc` from `findExplicitReferences` over the main file's top-level decls (declarations included), mapped to the spelled token as `findOccurrencesWithinFile` maps D's occurrences. It is edited only when that decl is D;
       - it is a quote token the quote table resolves without ambiguity;
       - it is covered by an agreeing reference record.
     - If `findExplicitReferences` misses a declaration that a declaration macro injected (the #570 family), also count the main file's `NamedDecl`s whose `getLocation()` is a file location inside an invocation extent. Step 1's list shows whether this is needed (`example-grammar` 10:30).
     - Otherwise the invocation decides (statuses 3 ignored):
       - no record, or only status 3 or 2: `the invocation did not expand`;
       - statuses that mix 2 with 0 or 1: `the invocation's expansions disagree`;
       - any status 1: `the invocation reported an error and the token has no record`;
       - status 0 and truncated: `the invocation's records were truncated`;
       - status 0 and not truncated: proven, not edited.
     - Quote tokens inside an extent that has an invocation record are decided here, not by `quoteTokenRenameEdits`. Quote tokens elsewhere keep today's rule unchanged.
  4. **Other affected files:** an identifier token spelled like the old name inside an invocation extent that is not one of the file's adjusted index ranges refuses with `the invocation is in another file`. The scan uses `syntax::tokenize` on a `SourceManagerForFile` (keywords classified), then `macroInvocationExtents`.

- [ ] **Step 1: Find every pin the rule could flip, before writing code.**
  - **Refusals.** Today's quote refusal tests (`TokenSequenceQuote*`, `CrossFileRenameTests.TokenSequenceQuote*`) put their tokens in `^^{}` bodies inside `__macro` definitions, outside any invocation extent (read 2026-12-14). Confirm this for every refusal expectation in `RenameTests.cpp`, and list any token that lies inside `name!(...)`.
  - **Successes.** On the current build, run the full replay and `ClangdTests --gtest_filter='RenameTest.*:CrossFileRenameTests.*:PrepareRename*:TokenSequence*:LocateSymbol*:FindReferences*:DocumentHighlights*'`. Record the counts; all pass.
  - For every success pin among them (an `N edits` replay line, or an expected edit set in a test), list each spelled token of the old name inside a `name!(...)` extent, with its invocation's status. Get the statuses by compiling the scenario's `t.cpp`, or the test's code, with `-Rmacro-record` on Task 2's build.
  - A token in a status-1 or status-2 extent must be proven by rule 3's first clause (an AST reference or declaration). Known cases:
    - `example-grammar` `rename-user-code` (`4 edits`): `term` at 10:30 in `grammar!(typo { expr = trem; term = "x"; })`. The invocation is status 1 (located error on `trem`, body returned, recovery used; inferred from `Sema::EvaluateMacroExpansion`), and its recovery declares `typo::term` there. The token is proven and not edited, so the pin stays.
    - `example-sql` `rename-age`: Task 11 updates it.
  - If any listed token would refuse under the rule, or any refusal token lies inside `name!(...)`, stop and report before Step 3.
- [ ] **Step 2: Write the failing tests** (`RenameTests.cpp`, shared code of Task 5 plus the macros named below):
  - `RenameTest.MacroReferenceRenameThrough`: `rt!` refers with `rename_through` to `lib::target` at `target`. Renaming from the declaration, and from the token, gives the same two edits: declaration and token.
  - `RenameTest.MacroReferenceWithoutRenameThroughRefuses`: from `ok`, the error contains `macro invocation would not be updated`, the file and `(the macro does not rename 'lib::target' through this token)`.
  - `RenameTest.MacroReferenceWithoutRenameThroughBeatsAnchor`: the macro returns `^^{ ((void)lib::\(ts[0]), 0) }` and refers to `ts[0]` without `rename_through`. Renaming `lib::target` from its declaration edits the declaration and a plain C++ use `int u = lib::target;`, not the token (two edits). Renaming from the token refuses as above.
  - `RenameTest.MacroReferenceSpellingDiffers`: `rt!(tgt)` refers to `lib::target` with `rename_through`. Renaming `lib::target` refuses with `(the token's spelling differs from 'target')`.
  - `RenameTest.MacroReferenceSpansTokens`: a two-token record with `rename_through` refuses with `(the reference spans several tokens)`.
  - `RenameTest.MacroInvocationLocatedErrorRefusesUnrecordedToken`: `half!(a target)` refers `ts[0]` to `lib::widget`, then reports `__error`. Renaming `lib::target` refuses at `target`'s line:column with `(the invocation reported an error and the token has no record)`.
  - `RenameTest.MacroInvocationLocatedErrorDeclProvesToken` (a guard for rule 3's first clause; it passes before and after):

    ```cpp
    namespace lib { int target = 1; }
    __macro decl_bad(token_sequence ts) {
      (void)mx::__recover(@@{ int \(ts[0]) = 0; });
      (void)mx::__error(ts[1], "bad");
      return @@{ int \(ts[0]) = 0; };
    }
    namespace other { decl_bad!(target oops); } // error-ok
    int u = lib::target;
    ```

    Renaming `lib::target` succeeds with two edits, its declaration and `u`'s use. The `target` in the status-1 invocation is the declaration of `other::target`, so it is proven and not edited.
  - `RenameTest.MacroInvocationExpandedProvesUnrecordedToken`: `ignore!(target)` returns `^^{ 0 }`. Renaming `lib::target` succeeds with one edit, at the declaration.
    - This replaces today's `the token has no expansions` refusal for that token, as the spec's rule asks (an expanded invocation proves its tokens).
    - It is new behaviour, not a flipped test. Step 1 proved no existing test pins it.
  - `RenameTest.MacroInvocationFailedRefuses`: `std::constexpr_error_str` (status 2) gives `(the invocation did not expand)`.
  - `RenameTest.MacroInvocationTruncatedRefuses`: 4097 references to `lib::widget` on `ts[0]` and `target` as `ts[1]`. Renaming `lib::target` gives `(the invocation's records were truncated)`.
  - `RenameTest.MacroInvocationNoRecordRefuses`: `#define CALL ignore!(target)` plus `int z = CALL;` gives `(the invocation did not expand)` at the `#define` line.
  - `RenameTest.MacroInvocationKeywordIsNotAHead`: `int count = 0; int f() { return !(count); }`. Renaming `count` succeeds with two edits; this passes before and after.
  - `CrossFileRenameTests.MacroInvocationInOtherFileRefuses`: `b.cc` has `int u = lib::target + ignore!(target);`. A cross-file rename of `lib::target` refuses with `(the invocation is in another file)`.
  - `CrossFileRenameTests.MacroInvocationAnchorInOtherFileIsProven`: the anchoring macro of `BeatsAnchor`, with `rename_through` added, edits `b.cc`'s token, an index reference.
  - `CrossFileRenameTests.MacroInvocationKeywordInOtherFile`: `b.cc` has `bool n = !(lib::target);`. It renames.

  Replay `macro-records`: add the step `{"line": 6, "col": 13, "label": "rename-ref", "pre": 300, "wait": 500, "request": "textDocument/rename", "newName": "renamed"}`, expecting `must-contain macro invocation would not be updated` (`ref!` has no `rename_through`), with a `never-contain edits` partner.
- [ ] **Step 3: Run them and see them fail.**
- [ ] **Step 4: Implement** per the rule. `unprovenOccurrences` takes the spelled tokens of the main file (`AST.getTokens().spelledTokens(SM.getMainFileID())`) and a `Proven` callback that Rename.cpp builds from the occurrence offsets, the quote table and `refsTo`/`entity`.
- [ ] **Step 5: Run** the same `ClangdTests` filter as Step 1, the clangd lit dir, and the full replay. Every success pin listed in Step 1 still passes.
- [ ] **Step 6: Commit** `[clangd] K3 rename and the rename rule for identifiers in macro invocations`.

### Task 7: K8 `__note(info, message)`

**Files:**
- Modify: `libcxx/include/__meta/token_locations.h` (an overload after the token `__note`s).
- Modify: `clang/lib/AST/ExprConstantMeta.cpp`: `macro_located_diagnostic` gets a branch for a first argument of reflection type. It is used for the note ID only; error and warning keep their token-only overloads.
- Test: create `clang/test/Reflection/expression-macro-note-at-declaration.cpp`; extend `libcxx/test/libcxx/meta/token_references.pass.cpp` and `clang/test/PCH/macro-records.cpp`.

**Interfaces:**
- Produces:

  ```cpp
  // A note at the declaration __entity designates. Returns false, recording
  // nothing, when the reflection has no declaration.
  consteval bool __note(info __entity, string_view __message);
  ```

  It passes `(__entity, __message.size(), __message.data(), 0u, token{}, token{}, 0, nullptr)` to `__metafn_macro_located_note`, so the existing 8-argument table entry holds.
- Consumes: Task 4's `getReflectedNamedDecl`.

- [ ] **Step 1: Write the failing tests.**

  ```cpp
  namespace lib { struct users { int age; }; }
  __macro check(token_sequence ts) {
    (void)mx::__error(ts[0], "cannot compare column 'age'");
    (void)mx::__note(^^lib::users::age, "column 'age' declared as 'int'");
    return ^^{ 0 };
  }
  int x = check!(age); // expected-error {{cannot compare column 'age'}}
  // expected-note@-6 {{column 'age' declared as 'int'}}
  ```

  - The `-verify` offset `@-6` is relative to the `int x` line and points at line 1 of the snippet; check it against the file.
  - A `WHERE` RUN with `-fdiagnostics-print-source-range-info` checks `[[# @LINE - 8]]:36: note: column 'age' declared as 'int'`: the note sits at `age`'s name, column 36.
  - A kinds case: `__note(^^int, "x")`, `__note(std::meta::reflect_constant(3), "x")` and `__note(^^::, "x")` return `false` and print nothing. `static_assert` on the macro's result, with `--implicit-check-not='note: x'`.
  - PCH: a `CASE_NOTE` section and RUN (Task 2's layout; this RUN uses `not`), with the header's `hdr::thing` as entity and message `thing declared here`. Write `namespace hdr { inline int thing = 0; }` on its own line of `Inputs/macro-records.h` (Task 4), so the check is `macro-records.h:[[#]]:28: note: thing declared here`, column 28 being `thing`.
- [ ] **Step 2: Run and see them fail; implement.**
  - In `macro_located_diagnostic`, when `Args[0]->getType()->isReflectionType()`:
    - evaluate the reflection and call `getReflectedNamedDecl`; on `nullptr`, `Result = false`;
    - read the message like the token form (4096-byte cap);
    - `PD = Diagnoser(ND->getLocation(), DiagID); PD << Message`, with no range and no fix-it.
  - The note is buffered with the located items, so it follows the error it belongs to.
- [ ] **Step 3: Run** `llvm-lit -sv clang/test/Reflection clang/test/PCH` and libc++ `libcxx/test/libcxx/meta`. Commit `[clang] K8: __note(info, message) places a located note at a declaration`.

### Task 8: K9 `__hover` and `HoverInfo::MacroTexts`

**Files:**
- Modify (compiler):
  - `metafunction_ids.h` (append `__metafn_macro_hover`), `token_locations.h`, `vocabulary_allowlist.txt`;
  - `ExprConstantMeta.cpp` (`macro_hover`, table entry `{ Metafunction::MFRK_bool, 3, 4, macro_hover }`);
  - `SemaExpr.cpp` (re-emit hovers beside references; `trimMacroRecords` caps count and bytes).
- Modify (clangd): `Hover.h` (`HoverInfo::MacroTexts`), `Hover.cpp` (`getHover`, `present*`), `MacroRecords.cpp` (`hoverTexts`).
- Test:
  - create `clang/test/Reflection/expression-macro-hover.cpp` and `libcxx/test/libcxx/meta/token_hover.pass.cpp`;
  - extend the PCH and module `macro-records` tests;
  - `HoverTests.cpp`, `MacroRecordsTests.cpp`.

**Interfaces:**
- Produces:

  ```cpp
  // Hover text for the token (or __first..__last). Returns false, recording
  // nothing, for an empty text or tokens with no single file extent. A text
  // over 4096 bytes is cut on a UTF-8 boundary.
  consteval bool __hover(token __where, string_view __text);
  consteval bool __hover(token __first, token __last, string_view __text);
  ```

  `HoverInfo` gains `std::vector<std::string> MacroTexts; // innermost first`.
- Produces (presentation):
  - After the existing content, add one ruler, then each text.
  - A text's lines (split on `\n`) are consecutive paragraphs added with `appendText`. Texts are separated by a ruler.
  - A hover with only texts (empty `Name`) has no header: `presentDefault`'s `assert(!Name.empty())` becomes "Name is empty only when MacroTexts is not".
  - In PlainText, `Paragraph::renderPlainText` ends every paragraph with a blank line, a ruler adds `\n`, and `renderBlocks` trims both ends and collapses three newlines to two. So the lines of one text and the texts themselves are all separated by one blank line: `{"inner", "outer\nsecond"}` alone renders as `inner\n\nouter\n\nsecond`.
- Produces (precedence in `getHover`; the texts are always appended, innermost first):
  1. A K3 entity at the cursor (Task 5's branch, before the quote branch): its block, then the texts.
  2. At a quote token, `hoverTexts` is consulted before the quote branch returns. A resolved quote declaration gives its block, then the texts. An unresolved or ambiguous one gives the texts alone when there are any, else `std::nullopt` as today. The raw arguments of a status-1 invocation without a recovery are such tokens (`tr!`'s missing argument).
  3. Otherwise the normal hover (macro, declaration, or expression with its type and value), then the texts.
  4. When the normal hover is empty, the texts alone.

- [ ] **Step 1: Write the failing tests.** In `expression-macro-hover.cpp` (range-info RUN, `--implicit-check-not='remark: macro hover'`):

  ```cpp
  __macro hov(token_sequence ts) {
    (void)mx::__hover(ts[0], ts[1], "outer\nsecond line");
    (void)mx::__hover(ts[1], "inner √ x² − 1");
    return ^^{ 0 };
  }
  int h1 = hov!(alpha beta);
  // CHECK: [[# @LINE - 1]]:15:{[[# @LINE - 1]]:15-[[# @LINE - 1]]:25}: remark: macro hover text=outer
  // CHECK-NEXT: second line expansion=[[#H:]] [-Rmacro-record]
  // CHECK: [[# @LINE - 3]]:21:{[[# @LINE - 3]]:21-[[# @LINE - 3]]:25}: remark: macro hover text=inner √ x² − 1 expansion=[[#H]]
  ```

  - The probe 2026-12-14 showed remark arguments print raw: `\n` breaks the line, UTF-8 bytes print as written, `\t` prints a tab. Write the UTF-8 characters literally in the CHECK line.
  - **Caps:**
    - a 4097-byte text (4095 `a` + `é`) prints `text={{(a{255}){16}(a{15})}} expansion=` (the `é` is not split). LLVM regex caps a repetition count at 255, so `a{4095}` is an invalid pattern; the nested form matched a 4095-`a` input and rejected 4094 and 4096 (probe 2026-12-14);
    - 1025 one-byte hovers give `CHECK-COUNT-1024` and `truncated=1`;
    - 65 hovers of 4096 bytes give `CHECK-COUNT-64` (262,144 bytes is the cap) and `truncated=1`.
  - **Delivery and disagreement:** status 1 delivers; status 2 does not. The `dep`/`pick` pair gives two hover remarks with different texts at one extent.
  - **Empty text:** `static_assert(!...)` through the macro's result.
  - **PCH and module:** a `CASE_HOVER` section and RUN (Task 2's layout). `__macro hint(token_sequence ts) { (void)mx::__hover(ts[0], "from the header"); return ^^{ 1 }; }` gives `remark: macro hover text=from the header expansion=1`.
  - **ClangdTests:**
    - `Hover.MacroTextsAfterExpression`: the `hov` macro returning `@@{ 6 * 7 }`, hovered at `hov!(alpha be^ta)`. Expect `Name == "expression"`, `Value == "42"`, `MacroTexts == {"inner √ x² − 1", "outer\nsecond line"}`, `present(PlainText)` containing `Value = 42` and ending with `"\n\ninner √ x² − 1\n\nouter\n\nsecond line"`. The `tex!` replay's `hover-frac` shows that a raw-argument token of a resolved invocation has an expression hover today. Confirm the type and value with `clangd --check` at the token before pinning.
    - `Hover.MacroTextsInFailedInvocation`: `hov_bad` records the same two hovers, then `mx::__error(ts[0], "bad")`, and returns (status 1, no recovery). At `hov_bad!(alpha be^ta) // error-ok`: `Name.empty()`, the same `MacroTexts`, and `present(PlainText) == "inner √ x² − 1\n\nouter\n\nsecond line"`. Red today: the quote branch returns `std::nullopt` at an unresolved raw argument.
    - `Hover.MacroTextsAfterEntity`: K3 plus K9 on one token. `Name == "target"`, and `present(PlainText)` ends with `"\n\ninner"`.
    - `Hover.MacroTextsKeepDeclHover`: `int f(int x) { return hv!(x + 1); }`, where `hv` hovers its whole range and returns `^^{ \(ts) }`. At `x`: `Name == "x"`, `MacroTexts.size() == 1`.
    - `Hover.MacroTextsDisagree`: the `dep`/`pick` pair gives `MacroTexts.empty()` at the token.
    - `MacroRecords.PreambleRecordsLost`: extended with a hover in `inc.h`.
- [ ] **Step 2: Run and see them fail; implement** the compiler side (as Task 4, with `utf8PrefixLength` for the 4096-byte cut). Commit `[clang] K9: __hover records hover text as a macro hover remark`.
- [ ] **Step 3: Implement the clangd side.** `hoverTexts` sorts by extent length, then by expansion order. Sema re-emits hovers through `emitMacroRecordRemark`, as Task 4 does references. Commit `[clangd] K9: macro hover texts, innermost first, after the entity`.
- [ ] **Step 4: Run** the lit dirs, `ClangdTests --gtest_filter='Hover.*:MacroRecords.*'`, the clangd lit dir, libc++ `libcxx/test/libcxx/meta`, and the replay.

### Task 9: K10 snippet completion and the harness

**Files:**
- Modify (compiler):
  - `token_locations.h` (`__complete` gains `bool __snippet = false` as its last parameter, passed last);
  - `ExprConstantMeta.cpp` (`macro_complete`: table entry `10, 10` becomes `11, 11`; a new `isValidMacroSnippet`; stream `unsigned(Snippet)`).
- Modify (clangd):
  - `CodeComplete.cpp` (`MacroCompletionCandidate`, `CompletionDiagnostics::HandleDiagnostic`, the merge in `CodeCompleteFlow`);
  - `CodeCompletionStrings.h/.cpp` (`snippetToPlainText`).
- Modify (harness):
  - `cxx26/dev/clangd-replay/run.lua`: the completion item line;
  - `cxx26/dev/clangd-replay/init.lua`: capabilities.
- Create: `clang/test/CodeCompletion/cxx29-macro-supplied-completion-snippet.cpp`; scenario `cxx26/dev/clangd-replay/scenarios/macro-supplied-completion-plain/` (`t.cpp`, `flags` and `steps.json` copied from `macro-supplied-completion`, plus an `env` file).
- Test: `CodeCompletionStringsTests.cpp`, `CodeCompleteTests.cpp`, scenario `macro-supplied-completion`.

**Interfaces:**
- Produces:
  - `consteval bool __complete(token, string_view __label, string_view __insert_text, __completion_kind = text, string_view __detail = {}, string_view __documentation = {}, bool __snippet = false);`
  - `std::optional<std::string> snippetToPlainText(llvm::StringRef Snippet);` in `CodeCompletionStrings.h`.
- **Snippet grammar** (both sides; anything else is invalid):
  - text, where `\$`, `\}`, `\\` are escapes. At top level a bare `{` or `}` is text; `}` ends a placeholder only inside `${...}`;
  - `$N`, `${N}`, `${N:placeholder}` (placeholder recursive);
  - `${N|a,b|}` (`\,` and `\|` escape inside choices).

  N is decimal digits. There are no variables (`$TM_...`).
- **Compiler:** with `__snippet` true and invalid text, `macro_complete` returns `false` and records nothing.
- **Plain text:** `$N` and `${N}` become empty; `${N:p}` becomes the plain text of p; `${N|a,b|}` becomes `a`; escapes are unescaped. `std::nullopt` on invalid text.
- **clangd candidates:**
  - `MacroCompletionCandidate` gains `bool Snippet`. The dedup key is label, raw insert text and `Snippet`.
  - With `Opts.EnableSnippets`, a snippet candidate gets `InsertText = ""` and `SnippetSuffix = <snippet>`, so `render()` sends `insertTextFormat = Snippet` unchanged.
  - Without it, `InsertText = *snippetToPlainText(...)` (the candidate is dropped on `std::nullopt`) and an empty suffix.
- **Harness:**
  - `run.lua` appends ` insertTextFormat=2` to an item's line only when `it.insertTextFormat == 2`. All 95 existing `insertText=` expectation lines are plain text (none is a function or method item: grep 2026-12-14), so none changes.
  - `init.lua`: when `vim.env.REPLAY_SNIPPETS == "0"`, set `capabilities.textDocument.completion.completionItem.snippetSupport = false`. `run-all.sh` already passes a scenario's `env` file.

- [ ] **Step 1: Write the failing tests.**
  - **`cxx29-macro-supplied-completion-snippet.cpp`** (RUN copied from `cxx29-macro-supplied-completion.cpp`, `-code-completion-at` on the token). The macro offers three candidates:
    - `frac` (kind `keyword`) with insert text `frac{$1}{$2}` and snippet true;
    - `plain` with insert text `plain` (default);
    - `broken` with insert text `bad${` and snippet true.

    Checks:
    - `CHECK: remark: macro completion kind=6 label=frac insert=frac{$1}{$2} detail= documentation= snippet=1`
    - `CHECK: remark: macro completion kind=0 label=plain insert=plain detail= documentation= snippet=0`
    - `--implicit-check-not='label=broken'`

    The sentinel `kind=255 ... snippet=0` is still printed for the 129th candidate: extend `cxx29-macro-supplied-completion-limits.cpp`'s `COUNT` line with ` snippet=0`.
  - **`CompletionStrings.SnippetToPlainText`:**
    - `frac{$1}{$2}` gives `frac{}{}`;
    - `${1:x} + ${2:y}` gives `x + y`;
    - `${1|a,b|}` gives `a`;
    - `${1:outer ${2:inner}}` gives `outer inner`;
    - `\$1 a\}b \\` gives `$1 a}b \`;
    - `x$0` gives `x`;
    - `a}b` gives `a}b`;
    - `${1`, `$x` and `${1:a` give `std::nullopt`.
  - **`CompletionTest.MacroSnippetCandidate`:**
    - with `Opts.EnableSnippets = true`: the item `frac` renders with `textEdit->newText == "frac{$1}{$2}"` and `insertTextFormat == InsertTextFormat::Snippet`;
    - with `false`: `"frac{}{}"` and `PlainText`.
  - **Replay `macro-supplied-completion`:** append to `t.cpp` the macro `snip` (offers `hx_frac`, kind `text`, with `frac{$1}{$2}`, snippet true) and the line `void snippets() { snip!(fr); }`.
    - Expect: `completion-snippet must hx_frac edits= insertText=frac{$1}{$2} kind=1 detail= documentation= insertTextFormat=2`.
    - `macro-supplied-completion-plain` (env `REPLAY_SNIPPETS=0`) expects `completion-snippet must hx_frac edits= insertText=frac{}{} kind=1 detail= documentation=`. A `must` line matches the whole item, so this also proves the format field is absent.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement** the compiler side; commit `[clang] K10: __complete can mark its insert text as a snippet`.
- [ ] **Step 4: Implement** clangd and the harness; commit `[clangd] K10: macro snippet candidates, plain text for clients without snippets`.
- [ ] **Step 5: Run.**
  - `llvm-lit -sv clang/test/CodeCompletion clang/test/Reflection/macro-examples`;
  - `ClangdTests --gtest_filter='CompletionTest.*:CompletionStrings.*'`;
  - libc++ `libcxx/test/libcxx/meta libcxx/test/std/experimental/token-injection`;
  - the full replay: the `done` count equals the scenario count (one more than before), and FAIL is empty.

### Task 10: #570 and #582

**Files:**
- Modify: `clang-tools-extra/clangd/Selection.cpp`:
  - `SelectionVisitor::earlySourceRange`, `isRawArgumentName`, `claimTokensFor`;
  - `SelectionTree::commonAncestor` (the `SelectedViaRawArgument` logic).
- Modify: `clang-tools-extra/clangd/SemanticHighlighting.cpp` (`kindForDecl`; the declaration visitor that adds `ConstructorOrDestructor`).
- Test:
  - `SelectionTests.cpp`, `XRefsTests.cpp` (`TokenSequenceNavigation.DeclMacroRawArgument*`), `HoverTests.cpp` (`Hover.DeclMacroRawArgument`), `RenameTests.cpp` (`RenameTest.DeclMacroRawArgument`), `SemanticHighlightingTests.cpp` (`SemanticHighlighting.DeclMacroRawArgument`);
  - replay `example-grammar`, `example-args`, `example-bitflags`.

**Interfaces:**
- **Root cause** (inferred, not yet proven):
  - `ActOnDeclMacroInvocation` adds a marker `ConstevalBlockDecl` ahead of the declarations it injects. The marker wraps a `CXXMacroInvocationExpr` whose expansion is `(void)0`.
  - The AST dump (2026-12-14, `mk_struct!(aa);` at line 7) shows the marker at `<line:7:1, col:14>`, covering the argument `aa` at 7:12. The injected `CXXRecordDecl aa` has its name at 7:12, with its range in the macro body.
  - SelectionTree pops the marker before visiting its sibling, so the marker claims `aa`.
  - `VarDecl` escapes this through `earlySourceRange`; expression invocations have no marker and work.
- Produces:
  - **Marker claim.** A `ConstevalBlockDecl` with `getDeclMacroInvocation()`, and that `CXXMacroInvocationExpr`, claim only `[callee begin, LParenLoc]` and `RParenLoc`.
  - **Raw-argument names.** `earlySourceRange` returns `getLocation()` for any `NamedDecl` whose location is a file location while its range begins in a macro location. `isRawArgumentName` accepts an end that is a macro location or equal to the name (a `FieldDecl` `int \(name);`).
  - **Class over constructor.** When a `CXXConstructorDecl` or `CXXDestructorDecl` and its class share the raw-argument name location, `commonAncestor` prefers the class.
  - **Macro names.** `kindForDecl` returns `HighlightingKind::Macro` for a `FunctionDecl` with `isExpressionMacro()`, in declaration and expression position alike. The probe 2026-12-14 showed both are `function` today.
  - **Constructor modifier.** The declaration visitor skips a constructor or destructor whose location equals its parent's location, so the class token loses `ConstructorOrDestructor`.

- [ ] **Step 1: Confirm the root cause first.**
  - Add a temporary `dlog` (or run `ClangdTests` with `--debug-only=Selection`) on the existing `DeclMacroRawArgument` setup with `mk_struct!(a^a);`, and check that the marker claims `aa`.
  - If it does not, stop: record the actual claimant in #570, and fall back to the `earlySourceRange` extension alone, re-checking the tests below.
- [ ] **Step 2: Write the failing tests** (the probe code of 2026-12-14: `mk_struct`, `mk_var`, `mk_ns`, `mk_field`, `ex`, and `use_a`):
  - `TokenSequenceNavigation.DeclMacroRawArgumentDefinition`: definition at `aa`, `cc` and `dd` gives one result each, at the name. Today all give 0; `bb` gives one, today and after.
  - `Hover.DeclMacroRawArgument`: hover at `aa` gives `Name == "aa"` and `Kind == Struct`.
  - `RenameTest.DeclMacroRawArgument`: rename at `aa` edits the argument token and `use_a`'s `aa`.
  - **Uses inside a declaration expansion** (probe p570b): `mk_user!(aa)` expands to `int user_size = sizeof(\(name));`. Definition at that `aa` gives `aa`'s name. Today it gives 0.
  - `SemanticHighlighting.DeclMacroRawArgument`:
    - `mk_struct` at the invocation is `Macro`;
    - `ex` in `ex!(bb)` is `Macro`;
    - `aa` is `Class` with `Declaration|Definition` and without `ConstructorOrDestructor`.
  - **Replay flips** (gap pins, sanctioned by #570 and #582; their "Today (a gap)" comments go):
    - `example-grammar`:
      - `definition-rule-use` becomes `must-contain 1 results` and `must-contain 4:3`, dropping `never-contain 4:3`;
      - `rename-in-grammar` becomes `must-contain 3:12`, `must-contain 3:30`, `must-contain 4:3` and `never-contain no symbol at the given location`. Pin the exact `N edits` after checking every edit is a `term` token.
    - `example-args`: `definition-in-invocation` becomes `must-contain 1 results`, `must-contain 6:8`.
    - New pins:
      - `example-grammar` `semantic-tokens must-contain 2:1:7:macro`;
      - `example-bitflags` `semantic-tokens must-contain 3:1:8:macro`;
      - `example-bitflags` `semantic-tokens must-contain 3:11:11:class:declaration,definition` with `semantic-tokens never-contain 3:11:11:class:declaration,definition,constructorOrDestructor`.
    - Grep every expectation file for a `:function` pin at a macro name and flip it the same way.
- [ ] **Step 3: Run them and see them fail; implement.**
- [ ] **Step 4: Run.** `ClangdTests` (all: SelectionTree changes reach every feature), the clangd lit dir, and the full replay.
- [ ] **Step 5: Commit** `[clangd] Navigation at names a declaration macro makes (#570); macro names are macros and the class token is no constructor (#582)`.

### Task 11: `html!`, `qty!`, `sql!`: K3, K8, `html!` K10

**Files:**
- Modify: `cxx26/examples/macros/include/html.h`:
  - a new `namespace html_lib::attr` of documented `attr_info` objects; `attrs` built from them;
  - `start_tag` and the end-tag path: `__refers_to` instead of the anchor statement;
  - `attribute`: `__refers_to`;
  - `offer_tags`: a snippet for non-void tags.
- Modify: `cxx26/examples/macros/include/qty.h`:
  - `entry` gains `std::meta::info member`, filled by `unit_table()`;
  - `parse_units`: `__refers_to` instead of `anchors_`;
  - the unknown-unit path: `mx::__note` at the suggested unit;
  - the expansion drops the `do { \(anchors) ... }` wrapper.
- Modify: `cxx26/examples/macros/include/sql.h`:
  - `find_table` and `resolve` keep their anchors and add `__refers_to(..., true)`;
  - `check_qualifier`'s unaliased branch adds `(void)mx::__refers_to(t_[q], table_.type, true);` beside its role (Ruling R7);
  - `check_types`' note becomes `mx::__note(columns_[column.column].member, ...)` (the `columns_` field holding the member reflection).
- Test:
  - `clang/test/Reflection/macro-examples/{html,qty,sql}.cpp`, `sql-module.cppm`;
  - replay `example-{html,qty,sql}`, and a new scenario `example-sql-rename`;
  - `libcxx/test/std/experimental/token-injection/examples/` run tests (unchanged, must pass).

**Interfaces:**
- Consumes: K3 (Task 4), K8 (Task 7), K10 (Task 9), and clangd from Tasks 5 and 6.
- Produces: `html_lib::attr::<name>` for each of the 28 entries of `attrs`. Keyword names take a trailing `_` (`class_`, `for_`), and each has a doc comment ("The ... attribute: ..."). An attribute maps to its entity by `members_of(^^html_lib::attr)` and `extract<attr_info>(m).name`. `data-*`/`aria-*` attributes have no entity and no record.

- [ ] **Step 1: Write the failing tests.** Every replay line uses the scenario's own coordinates. New lines go at the end of each `t.cpp`, so existing pins keep their lines.
  - **`html.cpp` lit.**
    - A `REF` RUN (`-DCASE_VALID -Rmacro-record`) checks one `remark: macro reference entity='html_lib::tag::ul' rename=0` per start and end tag, and `entity='html_lib::attr::class_' rename=0`. None for `data-count`.
    - `FAILREF` (`-DCASE_FAIL`): `<ul></ol>` still records `entity='html_lib::tag::ul'` (status 1).
    - The `AST` block (about line 240 today) loses its anchor lines: `AST: DoExpr`, then `AST-NOT: CStyleCastExpr {{.*}} 'void' <ToVoid>`, then `AST: DoReturnStmt`.
    - `TAG` completion: `insert=html>$1</html>$0 ... snippet=1` for `html`, and `insert=br ... snippet=0` for `br`.
  - **`qty.cpp` lit.**
    - `REF`: `entity='units::m' rename=0` and `entity='units::s' rename=0` for `qty!(9.81 m/s^2)`.
    - `-verify`: `qty!(3 kmm)` adds `expected-note@qty.h:* {{unit 'km' declared here}}`.
    - The `AST` block (about line 118 today) becomes `CXXMacroInvocationExpr`, then `AST-NOT: DoExpr`, then `InitListExpr` and `value: Float 9.810000e+00`.
  - **`sql.cpp` lit.**
    - `REF`: `entity='shop::users' rename=1` for the table, and `entity='shop::users::age' rename=1` for each column token. Add `SELECT users.name FROM users` to the `REF` section: its qualifier `users` gets `entity='shop::users' rename=1` too.
    - `WHERE`: the type-mismatch note `column 'age' declared as 'int'` sits at the member's `{L:C}` in the test file. It is no longer on the query token.
    - The `AST` block (about line 209 today) is unchanged: the anchors stay.
  - **Replay `example-html`** (new lines 16 `auto labelled = html!(<label for="n">"Name"</label>);` and 17 `auto retag = html!(<d class="a">"x"</d>);`):
    - `hover-for` at 16:30: `must-contain variable \`for_\``, `must-contain html_lib::attr`, `never-contain NOTHING`.
    - `hover-end-tag` at the end tag `ul` of line 4: `must-contain variable \`ul\``.
    - `hover-failed-tag` at 5:24: `must-contain variable \`ul\``. Today the failed invocation has no anchor, so nothing.
    - `rename-tag` at `br`, 4:70 (a void element: K3, never linked by slice 3): `must-contain the macro does not rename 'html_lib::tag::br' through this token`, `never-contain edits`. 4:20 stays unpinned in this slice; slice 3 adds the tag-pair rename there, so no slice flips a pin.
    - `completion-after-lt` `html` line becomes `must html edits= insertText=html>$1</html>$0 kind=7 detail=element documentation=The html element: the root of a document. insertTextFormat=2`. The `br` line is unchanged.
    - `completion-before-attr` after `<d` on line 17: `must div edits= insertText=div kind=7 detail=element documentation=The div element: a generic block container.`, plain because the start tag continues.
  - **Replay `example-qty`** (new line 11 `constexpr auto mixed2 = qty!(3 km + 2 kmm);`):
    - `hover-km-failed` at 11:32: `must-contain The kilometre: 1000 metres.`, which survives the error on `kmm`.
    - `diagnostics must-contain Unknown unit 'kmm'; did you mean 'km'? (fix available) [related: Unit 'km' declared here]`. clangd capitalises related messages, as in `Element opened here`; check against the output.
    - `rename-km` at 3:30: `must-contain the macro does not rename 'units::km' through this token`, `never-contain edits`.
  - **Replay `example-sql`** (new line 14 `auto typed = sql!<^^shop>(SELECT name FROM users WHERE age = "x");`):
    - `diagnostics must-contain Cannot compare column 'age' of type 'int' with a string literal [related: Column 'age' declared as 'int']`.
    - `hover-age-failed` at 14:56: `must-contain field \`age\``.
    - `rename-age` becomes `must-contain 5 edits` plus `must-contain 14:56`; its other lines stay.
    - `rename-table` at 3:25 (new; Ruling R7's case). First add a `CASE_TABLE_REF` run to `sql.cpp` holding copies of the failed queries of lines 6, 7 and 10, and check which record `entity='shop::users'`. The review probe 2026-12-14 expects 6 and 7 to record it and 10 not to (`select_list` fails before `FROM`).
      - As expected: `must-contain at 10:45 (the invocation reported an error and the token has no record)` and `never-contain edits`.
      - If all three record it: `must-contain 9 edits`, then `must-contain` each of 3:25, 5:49, 6:42, 7:44, 9:49, 10:45, 11:47, 13:50 and 14:44, and `never-contain would not be updated`.
      - Otherwise the refusal at the first unrecorded `users` in file order.

      Record which in the commit message. Do not change `sql!`'s parser to force either.
  - **New replay `example-sql-rename`** (`flags` from `example-sql`). Its `t.cpp` is `example-sql`'s lines 1-3 plus line 4 `auto qualified = sql!<^^shop>(SELECT users.name FROM users);`, so no failed query blocks a table rename. The step is `{"line": 3, "col": 24, "label": "rename-table", "pre": 300, "wait": 500, "request": "textDocument/rename", "newName": "members"}`. Expect `must-contain 3 edits`, `must-contain 3:25`, `must-contain 4:38` (the qualifier), `must-contain 4:54`, and `never-contain would not be updated`. Without the `check_qualifier` record, 4:38 is left stale.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement.**
  - **`html!`.** The end-tag snippet is offered only when the token after the completion token is not `>`, `/` or an identifier (nothing of the start tag follows). Void elements stay plain.
  - **`qty!`.** The note is placed only when `suggest` found a unit.
  - **`sql!`.** Keep both anchors. `__refers_to(t_[i], table_info, true)` sits in `find_table`; `__refers_to(t_[column.at], member, true)` in `resolve`, before any error that can follow; `__refers_to(t_[q], table_.type, true)` in `check_qualifier`'s unaliased branch. The full replay then has one more scenario (`example-sql-rename`).
- [ ] **Step 4: Run.**
  - `llvm-lit -sv clang/test/Reflection/macro-examples`;
  - libc++ `libcxx/test/std/experimental/token-injection`;
  - the examples build and ctest;
  - the full replay.
- [ ] **Step 5: Commit** `[examples] html!, qty!, sql!: token references, notes at declarations, end-tag snippet`.

### Task 12: `tr!` and `tex!`: K9, `tex!` K10

**Files:**
- Modify: `cxx26/examples/macros/include/tr.h`: `read_key`, or `rewrite` once the entry is known, records `__hover(t_[key_first], t_[key_last], text)`.
- Modify: `cxx26/examples/macros/include/tex.h`:
  - new `unicode(node)` and `format_value(double)`;
  - hover records in `parse_command`, `parse_frac`, `parse_sqrt`, `parse_group`, `parse_power` and the top level;
  - the completion block passes `snippet` for `frac` and `sqrt`.
- Create: scenario `cxx26/dev/clangd-replay/scenarios/example-tex-plain/` (`t.cpp`, `flags` from `example-tex`, `env` with `REPLAY_SNIPPETS=0`, one completion step).
- Test: `clang/test/Reflection/macro-examples/{tr,tex}.cpp`; replay `example-tr`, `example-tex`, `example-tex-plain`.

**Interfaces:**
- **`tr!`:** one hover record over the whole key (first to last segment) with the message text verbatim. The completion documentation stays (Deviations).
- **`tex!` command texts:** a record over `\`..name for every `commands[]` entry, with the entry's `doc`.
- **`tex!` formula text:**
  - The whole argument gets one record: `unicode(root)`, followed by ` = ` and `format_value(v)` when the formula is constant.
  - Every constant `\frac`, `\sqrt`, group or power node whose extent differs from the whole formula's gets `unicode(node) = value`.
  - Exception: an atom (a number, a letter, or a symbol command such as `\pi`), or a group around one, gets no value record. `parse_group` returns the inner node widened to the braces, so without this `{5}` and `{2}` in `\frac{1 + \sqrt{5}}{2}` would record `5 = 5` and `2 = 2`, and `{\pi}` would record `π = 3.14159`.
  - Non-constant sub-formulas get no record.
- **`unicode` rules:**
  - `−` (U+2212) for minus, with spaces when binary;
  - `·` for `\cdot`, `×` for `\times`;
  - `a / b` for `\frac`, with a side parenthesised unless it is an atom;
  - `√x` for an atom, `√(…)` otherwise;
  - superscript digits, `⁻` and `ⁿ` for an exponent made only of those, otherwise `^(…)`;
  - Greek letters and `π` as their characters; a subscript kept as `x_i`;
  - implicit products joined by one space, `(π / 4) d² + b`.
- **`format_value`:** constexpr, like `%g` with 6 significant digits: `1.61803`, `2.23607`, `3.23607`, `0.785398`, `2`, `1.5e+07`. `std::format` of a `double` is not constexpr in this fork (probe 2026-12-14: "non-constexpr function 'format<double, std::format_context>'").

- [ ] **Step 1: Write the failing tests.**
  - **`tex.cpp` `HOVER` RUN** (`-DCASE_HOVER -Rmacro-record`, `--implicit-check-not='remark: macro hover'`). A new `CASE_HOVER` section holds only two formulas, so every hover remark is listed. `constexpr double golden = tex!(\frac{1 + \sqrt{5}}{2});` gives five:
    - `remark: macro hover text=A fraction: the numerator a over the denominator b, each in braces.`
    - `text=The square root of x, in braces.`
    - `text=√5 = 2.23607`
    - `text=1 + √5 = 3.23607`
    - `text=(1 + √5) / 2 = 1.61803`

    `double area(double d, double b) { return tex!(\frac{\pi}{4} d^2 + b); }` gives four: the `\frac` text, `text=The constant pi.`, `text=π / 4 = 0.785398`, and `text=(π / 4) d² + b` (no value).
  - **`tex.cpp`, more cases:**
    - `COMMAND` completion: `insert=frac{$1}{$2} ... snippet=1` and `insert=sqrt{$1} ... snippet=1`; `pi` keeps `snippet=0`;
    - `format_value` cases through `static_assert` in a libc++ example run test, if `tex.h` exposes it (otherwise through hover texts only).
  - **`tr.cpp` `HOVER` RUN:** `remark: macro hover text=Hello, {name}! expansion=` over `greeting.hello`. Under `CASE_FAIL`, the missing-argument invocation still records it (status 1).
  - **Replay `example-tex`:**
    - `hover-frac` at 3:33 keeps `must-contain Type: \`double\`` and `must-contain Value = \`1.618034e+00\``, and adds `must-contain A fraction: the numerator a over the denominator b`, `must-contain = 1.61803` and `must-contain √5` (the K9 texts follow the expression hover). Its gap pin `never-contain A fraction` goes.
    - New `hover-sqrt` at 3:43: `must-contain The square root of x`, `must-contain 2.23607`, `must-contain 3.23607`, `must-contain Type: \`double\``.
    - New `hover-five` at 3:48: `must-contain √5 = 2.23607`, `never-contain 5 = 5`. New `hover-two` at 3:52: `must-contain (1 + √5) / 2 = 1.61803`, `never-contain 2 = 2`.
    - `hover-b` keeps its lines and adds `must-contain d² + b`.
    - `completion-command` `frac` line becomes `must frac edits= insertText=frac{$1}{$2} kind=14 detail=\frac{a}{b} documentation=<unchanged> insertTextFormat=2`.
    - `example-tex-plain` expects the same item as `insertText=frac{}{}` with no format field.
  - **Replay `example-tr`:**
    - `hover-key` at `hello` on line 4: `must-contain Hello, {name}`, `never-contain items in your cart`;
    - `hover-key-failed` at `hello` on line 5: `must-contain Hello, {name}`.
- [ ] **Step 2: Run them and see them fail; implement.** Pin the replay's markdown output only with substrings free of escapes; check each against a run before pinning.
- [ ] **Step 3: Run** `llvm-lit -sv clang/test/Reflection/macro-examples`, libc++ `libcxx/test/std/experimental/token-injection`, the examples build and ctest, and the full replay.
- [ ] **Step 4: Commit** `[examples] tr! and tex!: hover texts, tex! command snippets`.

### Task 13: Docs, gate, editor check, cost, close

**Files:**
- Modify:
  - `clang/docs/LanguageExtensions.rst`, section "Macro diagnostics and editor roles (fork extension)";
  - `cxx26/examples/macros/README.md`;
  - `libcxx/utils/vocabulary_allowlist.txt` (if the audit asks).

- [ ] **Step 1: Docs.**
  - **`LanguageExtensions.rst`:**
    - `__refers_to`, `__note(info, ...)`, `__hover`, `__complete`'s snippet flag and grammar;
    - `-Rmacro-record` and the four remark formats with their statuses and caps;
    - the delivery rule;
    - the clangd precedence and the rename rule (the reasons as listed in Task 6).
  - **README:**
    - remove the K3, K8, K9, K10 limit lines, and the table's "no attribute hover (K3)", "hover stops on an error", "no note at the C++ member (K8)", "no command hover (K9)", "`\frac` inserts no snippet (K10)" and "hover and rename stop on an error (K3)" items;
    - remove the #570 and #582 bullets under "clangd bugs";
    - add these limits:
      - "renaming a support entity (`html_lib::tag::ul`, `units::km`) never edits markup, and find-references from it no longer lists markup in other files";
      - "renaming a `grammar!` rule does not rename names made from it (`parse_<rule>`)";
      - "`sql!` has no ambiguous-column error (one table per query)";
    - update the K→issue sentence.
- [ ] **Step 2: Gate,** on the last commit, in this order, stopping at the first failure:
  1. `nice ninja -C build-llvm -j6`
  2. `nice ninja -C build-llvm -j6 clang-test-depends ClangUnitTests ClangdTests`
  3. `cxx26/dev/testrun.sh check-clang`
  4. ClangdTests (all)
  5. clangd lit
  6. libc++ `libcxx/test/std/experimental/token-injection libcxx/test/libcxx/meta` at `std=c++29`, cache wiped
  7. the full replay (`done` count equal to the scenario count, empty FAIL)
  8. `ninja -C build-examples -t clean`, then the examples build with ctest

  Record each step's result for the closing comment.
- [ ] **Step 3: Vocabulary audit.**
  - Assemble the include dir as in slice 1 (`libcxx/include` plus `__config_site` and `__assertion_handler` from `build-libcxx/include/c++/v1`).
  - Clone the draft at tag `n5050` with `--depth 1` into scratch.
  - Run `python3 -I libcxx/utils/vocabulary_audit.py --draft <draft> --sd6 libcxx/utils/sd6_lib_macros.txt --allow libcxx/utils/vocabulary_allowlist.txt --clang build-llvm/bin/clang++ --include <dir> --std c++29` (extension names are checked only at `c++29`; the default is `c++26`).

  The expected result is `0 unexplained entries`. `__refers_to` and `__hover` are allowed by Tasks 4 and 8.
- [ ] **Step 4: Neovim check.** Run `cxx26/dev/nvim-check/run.sh` on the scenarios' `t.cpp` files and grep:
  - `example-grammar`: `TOKEN 2:1:7:macro`;
  - `example-bitflags`: a `TOKEN 3:11:11:class` line without `constructorOrDestructor`;
  - `example-html`: `TOKEN 16:30:3:property` (`for` keeps its role; K3 does not recolour it);
  - `example-sql`: line 14 has the `DIAG` `Cannot compare column 'age'`.

  `LEGEND` is unchanged from slice 1.
- [ ] **Step 5: Cost.**
  - Run `cxx26/dev/macro-examples/measure-clangd.sh build-llvm/bin/clangd <example> <count>` for `html 300`, `sql 100`, `qty 200`, `tr 300`, `tex 200`, `grammar 60`, `bitflags`, `args` and `json` at their lit sizes. Compare with slice 1's table (#558 closing comment).
  - Compile-side remark cost: the median of three `build-llvm/bin/clang++ <flags> -fsyntax-only` runs on `gen_large.py html 300` and `sql 100`, with and without `-Rmacro-record -Rmacro-role`.
  - Table-build cost: the same `measure-clangd.sh` runs. The table is built inside `clangd --check`, so a delta over slice 1 is the table plus the remarks.
  - Any delta that grew by more than 1 s gets a performance issue before the close.
- [ ] **Step 6: Prune** `Output/` under `build-llvm/tools/clang/test` and `build-libcxx/libcxx/test`.
- [ ] **Step 7: Close** (the executor's job, after advisor validation; the plan writer does not close).
  - Ask the advisor to validate.
  - Push `cxx29` and confirm `git ls-remote` equals HEAD.
  - Then, chained with `&&`:
    - tick the #559 checklist, leaving the Sema.h item open with "carried as Pending Sema.h edits; SemaExpr.cpp half done in <sha>";
    - comment with the gate table, the Neovim results, the cost table and the `rename-table` outcome (Ruling R7);
    - close #559;
    - close #570 and #582 with a pointer to the commit;
    - tick slice 2 on epic #565.

---

## Coverage

| Item | Where |
|---|---|
| K3 `__refers_to` (compiler, libc++) | Task 4 |
| K3 hover, definition, references, highlight, colour | Task 5 |
| K3 rename (`rename_through`, spelling, refusal from the token) | Task 6 |
| K8 `__note(info, message)` | Task 7 |
| K9 `__hover`, innermost first, `HoverInfo::MacroTexts` | Task 8 |
| K10 snippet flag, plain-text stripping, clients without snippets | Task 9 |
| #570 navigation at names a declaration macro makes | Task 10 |
| #582 macro name kind, class token without the constructor modifier | Task 10 |
| #559 Sema.h comment | Pending Sema.h edits (Global Constraints); the `SemaExpr.cpp` half in Task 2 |
| `MacroRecord` group, all new `.td` IDs (incl. K4 `macro link`) | Task 1 |
| `isExpressionMacroRecordDiag`, `getMacroRecordKind` | Task 1 |
| `MacroRecordDiagnostics` buffer and caps | Task 1 (buffer), Tasks 2/4/8 (Sema trims) |
| `mapRecordRange` | Task 1, tested in Tasks 2 and 4 |
| invocation record | Task 2 |
| remarks emitted without the instantiation context (`emitMacroRecordRemark`) | Task 2 |
| `MacroRecordTable`, `OrigSrcMgr` filter (roles too), swallowed notes | Task 3 |
| precedence rules | Task 5 (highlight, navigation), Task 8 (hover) |
| K3 rename rules, `macroRenameError` | Task 6 |
| identifier rename refusal rule (main file, other files) | Task 6 |
| K4 `link`/`linkGroup` | ruling: reserved for slice 3 (Deviations) |
| per-kind disagreement, PCH, module, preamble tests | Tasks 2+3 (invocation), 4+5 (reference), 8 (hover) |
| `html!` K3 tags and attributes, K10 end-tag snippet | Task 11 |
| `sql!` K3 tables and columns with `rename_through`, K8 note | Task 11 (tables: Ruling R7) |
| `sql!` ambiguous-column note | ruling: documented limit (no joins; Deviations) |
| `qty!` K3 units, K8 | Task 11 |
| `tr!` K9; completion-documentation workaround | Task 12; ruling: kept (Deviations) |
| `tex!` K9 command docs, Unicode formula and values; K10 `\frac`, `\sqrt` | Task 12 |
| anchors: which go, which stay | Deviations; Task 11 |
| harness `insertTextFormat`, snippet-off scenarios | Task 9, Task 12 |
| #570/#582 replay flips (grammar, args, bitflags) | Task 10 |
| docs, gate, vocabulary audit, Neovim, cost, close | Task 13 |
