# Macro example suite, slice 4 - Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Positions inside tokens.
- K5 `__slice(token, begin, end)` is a token that stands for part of another token's spelling.
- K6 `__id(slice)` is an injected identifier that keeps the slice's position.

Diagnostics, fix-its, roles and records accept slices. clangd serves hover, navigation, highlighting and rename at those positions. `format!`, `regex!`, `json!` and `tex!` report errors at the character, and the names they make from user text become real references.

**Architecture:**
- **The slice token.** A slice is a `clang::Token` with:
  - kind `tok::unknown` and the flag `Token::IsSlice`;
  - the piece's start as its location, and the piece's byte length;
  - `PtrData` holding the piece's text, allocated in the `ASTContext`.
- **Records.** Every record maps a token pair through `mapRecordTokenRange`, a token-taking form of slice 2's `mapRecordRange`. A slice ends at its start plus its length, never at a re-lexed end. Located diagnostics, fix-its and roles move onto it, which also fixes two #586 items.
- **`__id(slice)`** gives an identifier at the slice, with `IsSlice` set. Task 1 decides between two representations:
  - **Candidate.** The parser gives each such identifier a token-split location (`Preprocessor::SplitToken`, as `>>` does). Every consumer that re-lexes then measures exactly the slice.
  - **Named fallback.** A plain file location, kept only where a raw re-lex at the slice start ends exactly at the slice end.
- **clangd:**
  - Role records may carry a range.
  - A final pass keeps semantic tokens from overlapping.
  - `MacroRecordTable` gains the main file's located identifiers, from one AST walk. Hover, navigation, references, highlights and rename consult them before SelectionTree.
  - Rename edits the bytes inside string literals, and refuses inside any other token (owner decision).

**Tech Stack:**
- Language: the C++29 fork (P4380 expression macros, P2996 reflection), with `<__meta/token_locations.h>` (`std::meta::__x`).
- clang: `Token`, `Preprocessor::SplitToken`, `relocateExpansionTokens`, the constant evaluator, `DiagnosticRenderer`.
- clangd: Diagnostics, MacroRecords, SemanticHighlighting, Hover, XRefs, Rename.
- Tests: clang lit/FileCheck, libc++ lit, ClangdTests, the clangd replay harness, `cxx26/dev/nvim-check`, `clang-check --syntax-tree-dump`.

**Spec:** `cxx26/dev/macro-examples/macro-examples-design.md`:
- "API additions", rows K5 and K6, and the precedence and rename paragraphs after the table;
- "Anti-goals" and "Evidence per slice";
- the `format!`/`println!`, `regex!`, `json!` and `tex!` sections.

The slice-1, slice-2 and slice-3 plans (`slice-1-plan.md`, `slice-2-plan.md`, `slice-3-plan.md`) hold unless restated here. Slice 3's names are cited from its plan draft of 2026-12-14, and Task 1's drift check confirms them against what landed.

**Issues:**
- #561 (this slice), epic #565.
- Folded in, as far as K5/K6 reach:
  - #575: insert before a token through an empty slice. Whitespace-aware removal becomes expressible; the gaps plan adopts it.
  - #576: a generated identifier at a user slice. Located generated code in general stays in the gaps plan.
- #586: two items are fixed and tested here; the gaps plan only ticks them:
  - the G4 range inside a preprocessor macro argument;
  - a range role across non-adjacent macro arguments.
- New gaps go to #561 as comments.

Execution: subagent-driven (owner's choice for slice 1)

## Global Constraints

- **Scratch.** `T` = the executor's job scratch directory (never inside the repo). Scratch files, probes and logs go under `$T/...`.
- **C++29 only.** Tests use `-std=c++29`. libc++ tests under `libcxx/test/libcxx/meta/` carry their own `UNSUPPORTED: c++03, ..., c++26`.
- **New names.** Only `std::meta::__x::__slice` and `std::meta::__x::__id`:
  - declared only in `<__meta/token_locations.h>`, with no export from `<meta>` or `import std;`;
  - each gets an allowlist entry (`extension-name std::meta::__x::__slice`, `extension-name std::meta::__x::__id`).
- **Metafunction ids** are position-indexed and never reordered.
  - Append `__metafn_macro_slice`, then `__metafn_macro_id`, after the last landed id. That is slice 3's `__metafn_macro_link`, which follows slice 2's `__metafn_macro_hover`; Task 1 checks.
  - `Metafunctions[]` gains, at its end and in the same order: `{ Metafunction::MFRK_token, 3, 3, macro_slice }` and `{ Metafunction::MFRK_token, 1, 1, macro_id }`.
- **Token flags.** One edit (Task 1, commit A) adds `IsSlice = 0x2000` and `HasCompletionPoint = 0x4000`.
  - `HasCompletionPoint` is for slice 5 (#562); nothing reads it in this slice.
  - `0x8000` stays free.
- **Offsets** are byte indices into the spelling that `std::meta::stringize(token)` gives, with quotes, prefix and raw delimiters counted. For a literal that is its source text (`getLiteralData()`).
- **No new diagnostic IDs, and no `.td` edit except `PropertiesBase.td`** (Task 2's serializer for slice text).
  - A slice role is `remark_macro_role` with a char range.
  - Misuse goes through `DiagnoseReflectionKind` (note `metafn_expected_reflection_of`, "expected a reflection of %0"), as `tokens_subseq` does.
- **Whole-token output is unchanged.** Rangeless role remarks, single-token located diagnostics without a range, and whole-token fix-its print as before. The intended exceptions are the two #586 fixes, and fix-its inside pp macro arguments, which `isUsableFileLoc` drops today and which now appear (Task 3).
- **Valid programs keep their meaning.**
  - `__id(s)` declares and names exactly what `std::meta::id` of the same text would. Only the location differs.
  - A program using neither function compiles exactly as before.
- **Representation.** Task 1 posts the decision on #561.
  - **(candidate)** and **(fallback)** mark text that applies to one outcome only.
  - Under both, re-lexing from the slice start ends at the slice end for every string-literal piece the examples use: names in `format!`, `regex!` and `json!`. Only letters inside a pp-number differ (`tex!`).
- **Rename (owner, 2026-12-14).** Inside a string literal, edit exactly the bytes when they equal the old name. Inside any other token, refuse, with a reason naming the location.
- **Pending Sema.h edit** (carried from slice 2): the `BuildExpressionMacroExpansion` declaration comment (#559). No task here touches `Sema.h`.
- **Builds.**
  - `nice ninja -C build-llvm -j6 <targets>` at most; `-j4` when `free -g` shows under 16 GiB available.
  - Commit A's `Token.h` edit rebuilds nearly all of clang: check `df -h .` first.
  - Never build while a lit run uses the compiler, and never run two lit runs on one build.
  - Wipe `build-libcxx/libcxx/test/__config_cache__` before every libc++ lit run.
  - Prune `Output/` after the gate.
- **Background jobs.**
  - Use `run_in_background`, and wait on the PID (`while kill -0 $PID`) or on a `DONE` marker.
  - Never `pgrep -f`/`pkill -f`.
  - Arm a watchdog on every background job.
- **Lit scope.** A task touching an example header, the record transport or slice code runs the whole `clang/test/Reflection/macro-examples` dir.
- **Replay evidence.** `grep -c '^done '` equals the scenario count, and `grep FAIL` is empty.
- **Commits.**
  - One per task. Task 1 makes two for the candidate (A, then the spike B) and one for the fallback (A only). Task 7 may make two.
  - Styles: `[clang]`, `[clangd]`, `[libc++]`, `[examples]`, `[docs]`.
  - No `Co-Authored-By` or Claude trailers (owner rule).
  - No push before Task 11's gate.
- **GitHub.**
  - Always `gh ... -R spwn02/clang-cxx26`.
  - No private project names in issue text.
  - Closing #561 needs advisor validation.
- **Tests.**
  - Red first.
  - Exact values: remark text, `{L:C-L:C}` from `-fdiagnostics-print-source-range-info` (with slice 2's renderer fix, a char range prints its true exclusive end and an empty range prints `{L:C-L:C}`; every pin here is written that way), caret lines under `--strict-whitespace`, hover text, LSP fields.
  - Every replay `never-contain` has a `must-contain` on the same step.
  - Every `CHECK-NOT` is bounded, or backed by `--implicit-check-not`.
  - No refusal test flips to success. If one would, stop and report it.
  - Gap pins are flipped, never deleted.
- **Record-kind tests.** Slice roles (Tasks 3, 5) and located identifiers (Tasks 4, 6) each get:
  - two expansions of one invocation that disagree, one of them failed;
  - a PCH variant and a module variant;
  - the preamble-records-lost pin.
- **Commands.**
  - clang lit: `build-llvm/bin/llvm-lit -sv <paths>`
  - libc++: `nice ninja -C build-libcxx -j6 cxx-test-depends` (after `libcxx/include` changes), then `rm -rf build-libcxx/libcxx/test/__config_cache__ && libcxx/utils/libcxx-lit build-libcxx -sv --param std=c++29 <paths>`
  - ClangdTests: `nice ninja -C build-llvm -j6 ClangdTests && build-llvm/tools/clang/tools/extra/clangd/unittests/ClangdTests --gtest_filter=<f>`
  - clangd lit: `build-llvm/bin/llvm-lit -sv clang-tools-extra/clangd/test`
  - Replay: `bash cxx26/dev/clangd-replay/run-all.sh "$PWD/build-llvm/bin/clangd" > $T/replay.out 2>&1; grep -c '^done ' $T/replay.out; grep FAIL $T/replay.out`. Its exit code is unreliable.
  - Examples: `nice ninja -C build-examples -j6 && ctest --test-dir build-examples --output-on-failure`
  - Probe flags: `-std=c++29 -nostdinc++ -isystem libcxx/include -idirafter build-libcxx/include/c++/v1 -I cxx26/examples/macros/include -fsyntax-only`
- **Coordinates.**
  - `L:C` is 1-based: bytes for clang, characters for replay output.
  - Replay prints semantic tokens as `L:C:len:kind` and diagnostics as `sev:L:C1-C2:text`, with the end exclusive.
  - `steps.json` takes 1-based lines and **0-based** columns.

## Deviations from the design

- **Offsets count bytes of `stringize`'s spelling.** The spec says "source characters". The two agree for literals, and differ only for identifiers with a UCN or a line splice.
- **A slice needs source text.**
  - A slice of a token whose source text at its location is not its spelling has text but no location. That covers tokens from `std::meta::id`, `str_lit` and `tokenize`, and identifiers with a UCN or a splice.
  - `__id` still works on such a slice. Records at it get no position, like a token without a location today.
  - A `Token::HasCompletionPoint` token counts as having its source text, because slice 5 defines its offsets.
- **`__id` takes only a slice.** There is no API for a name that differs from the slice's text.
  - Mapped `json!` keys (`content-type` becomes `content_type`) and `args!` dashed flags keep landing in the header. This applies the spec's call for `args!` to `json!` as well.
  - Located generated code (the rest of #576) stays in the gaps plan.
- **Rename inside a non-string token is refused** (owner, 2026-12-14). Inside `4ac` there is no string to edit.
- **Other files.** An occurrence of the old name inside a string of an invocation in another file refuses the rename with `the invocation is in another file`. This extends slice 2's rule 4, per the spec's non-goal of cross-file DSL rename.
- **`format!` unmatched braces.**
  - Today each unmatched brace gets an error at the whole string, and the first error carries one fix-it rewriting the string.
  - Now each error is at its brace, with its own fix-it inserting the same brace before it: an empty slice, #575's insert-before.
- **`json!` key errors and declarations** sit on the key's contents, without the quotes.
- **Escaped strings.**
  - Positions go through a decoded-to-spelling offset map (`macro_kit::decode_string`), so they stay exact.
  - A name with an escape inside it (`{na\x6De}`) is made with `std::meta::id`, with no position.
- **Role kinds.** The spec says "marked" and leaves the kind open. This plan uses:
  - `operator` (20) for `format!` braces and specs;
  - `number` (25) for `format!` indices;
  - `keyword` (24) for `regex!` escapes.
- **(candidate)** The renderer's "expanded from here" note for a token split, whose spelling is in scratch space, is suppressed if M3's rule allows. Otherwise it is pinned.

## Review Focus

1. **Non-ASCII before a slice** (`"é{name}"`). The clang column counts bytes and LSP counts UTF-16. Hover, highlighting and rename must land on `name`. Tests: Task 6 `LocatedIdentifiers.NonAsciiBefore`; Task 8 `format.cpp` with `é`.
2. **One invocation expanded twice**, by `#define TWICE(x) x + x` around a capture or by two instantiations of a deferred invocation.
   - Agreeing identifiers give one hover and one edit.
   - Disagreeing ones give nothing, and rename refuses.

   Tests: Task 6 `LocatedIdentifiers.Duplicated` and `.Disagree`; Task 7 `RenameTest.LocatedIdentifierTwice`.
3. **A name declared in a string and used in C++.** Renaming the `regex!` member `year` edits the group name, the linked `\k<year>` and `->year`: three edits, and the renamed file compiles. Tests: Task 7 `RenameTest.LocatedMemberWithLinkCompiles`; Task 9 replay `example-regex-rename` step `rename-year`, plus the compile of the edited copy in Task 9 Step 4.
4. **A broken invocation holding the old name in a string.** `format!("{name} {")` reports an error and has no recovery. Renaming `name` refuses at the string's `name` with `(the invocation reported an error and the token has no record)`, and never leaves the capture stale. Test: Task 7 `RenameTest.LocatedIdentifierBrokenInvocationRefuses`.
5. **Cursor right after a located identifier** (`{name|}`). Hover and definition still find `name`, as `spelledIdentifierTouching` does. Test: Task 6 `LocatedIdentifiers.CursorAtEnd`.

---

## File structure

```
clang/include/clang/Lex/Token.h                   IsSlice, HasCompletionPoint, getSliceData/setSliceData, getIdentifierInfo guard (T1)
clang/include/clang/AST/PropertiesBase.td         slice text serialized (T2)
clang/include/clang/AST/Metafunction.h            mapRecordTokenRange beside mapRecordRange (T2)
clang/lib/AST/ExprConstantMeta.cpp                stale comment (T1); macro_slice, macro_id, makeLocatedIdentifier (T1,T2,T4); records (T3)
clang/lib/AST/ExprConstant.cpp, APValue.cpp       stringize of a slice; Profile adds slice text (T2)
clang/include/clang/Parse/Parser.h, clang/lib/Parse/{ParseReflect,ParseDeclCXX}.cpp   relocateExpansionTokens, splitSliceIdentifiers (T1,T4)
clang/lib/Frontend/DiagnosticRenderer.cpp         (candidate) scratch-space note skip, if M3 says so (T1,T4)
clang/lib/Tooling/Syntax/BuildTree.cpp            only if M5 needs a guard (T1)
libcxx/include/__meta/{token_locations.h,metafunction_ids.h}, libcxx/utils/vocabulary_allowlist.txt   (T1-T4)
clang-tools-extra/clangd/Diagnostics.{h,cpp}      MacroRoleRecord::End (T5)
clang-tools-extra/clangd/SemanticHighlighting.cpp slice roles, unsnapped extents, splitContainingTokens, located ranges (T5,T6)
clang-tools-extra/clangd/MacroRecords.{h,cpp}, ParsedAST.cpp   LocatedIdentifier and friends (T6)
clang-tools-extra/clangd/{Hover,XRefs}.cpp, index/SymbolCollector.cpp   located-identifier branches (T6)
clang-tools-extra/clangd/refactor/Rename.cpp      (T7)
cxx26/dev/clangd-replay/run.lua                   edit ranges + newText, location ends (T7)
cxx26/examples/macros/include/{macro_kit,format,regex,json,tex,sql}.h   (T8-T10)
NEW clang/test/Reflection/expression-macro-slice.cpp (T2,T3), expression-macro-located-identifier.cpp (T4)
NEW clang/test/PCH/macro-slices.cpp + Inputs/macro-slices.h (T2-T4); clang/test/Modules/macro-slices.cppm + Inputs/macro-slices-use.cpp (T3,T4)
NEW libcxx/test/libcxx/meta/token_slice.pass.cpp, token_slice.verify.cpp (T2,T4)
NEW cxx26/dev/clangd-replay/scenarios/located-identifiers/ (T6,T7)
clang/docs/LanguageExtensions.rst, cxx26/examples/macros/README.md (T11)
```

New tests under `clang/test/Reflection/` copy the RUN prefix and header of `expression-macro-roles-on-failure.cpp`, as slice 2 does. CHECK lines use `[[# @LINE - k]]`.

**Test macros.** These are defined in the new test files and copied into the clangd tests:
- `letter!(TOKEN, B, E)` injects `mx::__id(mx::__slice(TOKEN, B, E))`, with B and E read from the digits of `stringize` of their argument tokens.
- `piece!` is the same macro under another name, for string literals.
- `mkvar!(STR)` returns `^^{ int \(mx::__id(mx::__slice(ts[0], 1, size - 1))) = 0; }`.
- `at!(TOKEN, B, E)` reports `mx::__warning(slice, stringize(slice))` and returns `^^{ 0 }`.

---

### Task 1: Drift check, the `Token.h` bits, and the K5/K6 spike

**Files:**
- Commit A:
  - `clang/include/clang/Lex/Token.h`: the `TokenFlags` enum after `HasSeenNoTrivialPPDirective` (about line 90 today), and accessors beside `getLiteralData`;
  - `clang/lib/AST/ExprConstantMeta.cpp`: the comment in `getTokenSpellingEndLoc`;
  - `libcxx/include/__meta/token_locations.h`: the comment above `__token_begin`.
- Spike B, uncommitted until Step 6 and committed only for the candidate:
  - `metafunction_ids.h` and `token_locations.h`;
  - `ExprConstantMeta.cpp`: minimal `macro_slice` and `macro_id` (Step 4 lists what "minimal" leaves out), and the table entries;
  - `Parser.h` and `ParseReflect.cpp`: `relocateExpansionTokens`, and the new `splitSliceIdentifiers`;
  - `ParseDeclCXX.cpp`: the `ProcessTokenInjections` caller only (the inject-members loop is Task 4's);
  - `DiagnosticRenderer.cpp` and `BuildTree.cpp`, only if M3 and M5 call for them.
- The matrix files live outside the tree, in a scratch directory (`$T/slice4-matrix/`): `matrix.cpp` (M1, M2, M7), `m5.cpp` (error-free) and the M6 PCH/module files. Task 4 copies the accepted cases into `clang/test/Reflection/expression-macro-located-identifier.cpp`.

**Interfaces:**
- Consumes, checked against what landed:
  - From slice 2:
    - `mapRecordRange(const SourceManager &, const LangOptions &, SourceLocation First, SourceLocation Last)`, which ends at `Lexer::getLocForEndOfToken(Last)`;
    - `MacroRecordKind`, `getMacroRecordKind`, `remark_macro_role`;
    - `MacroRecordTable` with `Extent`, `entity`, `contains`, `refsTo`, `hoverTexts`, `invocations`, `invocationAt` and `unprovenOccurrences`;
    - `macroInvocationExtents`, `macroRenameError`, `findMacroInvocationTokenInText`, and slice 2's rename reasons;
    - slice 2 Task 1's fix to `TextDiagnostic::emitDiagnosticLoc`: a char range prints its true exclusive end (no `MeasureTokenLength` added), and an empty char range prints `{L:C-L:C}`. Without it every slice pin here is wrong (slice 2's `clang/test/Misc/diag-char-range-info.c` line 4, `printf("ab %dcd\n", 1.0)`, prints `{4:14-4:18}` before the fix and `{4:14-4:16}` after).
  - From slice 3:
    - `consteval bool __link(token __use, token __def)`, evaluated by `macro_link`;
    - `remark_macro_link` (`macro link expansion=%0`);
    - `MacroRecordTable::links`, `link`, `linkGroup`, `linksDisagree` and `isLinkDefinition`;
    - `linkedDeclaration(ParsedAST &, SourceLocation Def)`, which finds the declaration through K3 first, then SelectionTree at `Def`;
    - `joinMacroLinks` and `renameMacroLinkGroup` in `Rename.cpp`;
    - K4 drives definition, document highlight and rename only. It does not drive hover, references or semantic tokens.
- Produces:
  - `Token::IsSlice = 0x2000` and `Token::HasCompletionPoint = 0x4000`;
  - `const char *Token::getSliceData() const` and `void Token::setSliceData(const char *)`, both asserting `getFlag(IsSlice) && is(tok::unknown)`;
  - the decision comment on #561;
  - the Step 2 baseline.

- [ ] **Step 1: Drift check.**
  - Read the closing comments of #559 and #560 (`gh -R spwn02/clang-cxx26 issue view <n> --comments`).
  - `git grep` every Consumes name, plus `relocateExpansionTokens`, `macro_token_role`, `macro_located_diagnostic`, `makeMacroDiagnosticFixIt` and `getHighlightableSpellingToken`.
  - Read the tail of `metafunction_ids.h`.
  - Confirm slice 2's `emitDiagnosticLoc` fix and its lit test landed (`git grep -n isTokenRange clang/lib/Frontend/TextDiagnostic.cpp`). If it did not, stop: every `{...}` pin in Tasks 3 and 8-10 assumes it.
  - Confirm that `linkedDeclaration` still tries K3 first and SelectionTree last. Task 6 puts located identifiers between the two. If slice 3 changed that path, amend Task 6.
  - Record every difference as an amendment here and as a comment on #561, before Step 2. A missing consumed name stops the slice.
  - Record `ls cxx26/dev/clangd-replay/scenarios | wc -l`: 37 on 2026-12-14, plus slice 2's `macro-records` and `example-sql-rename` (39; slice 3 adds none).
- [ ] **Step 2: Baseline**, on the current binary. For `format 100`, `regex 20`, `json 300` and `tex 200`:
  - generate the file: `python3 clang/test/Reflection/macro-examples/Inputs/gen_large.py <ex> <n> > $T/<ex>.cpp`;
  - run `build-llvm/bin/clang++ <probe flags> -Xclang -print-stats $T/<ex>.cpp 2>&1`, and record the `local SLocEntries allocated` and `B of SLoc address space used` lines.
- [ ] **Step 3: Commit A.**
  - Add the two enumerators and the accessors.
  - Make `Token::getIdentifierInfo()` return `nullptr` for `is(tok::unknown) && getFlag(IsSlice)`. Otherwise it would read the slice text in `PtrData` as an `IdentifierInfo *` (`tok::eof` is the precedent for `PtrData` on a non-literal token). An `__id` identifier, of kind `tok::identifier`, still returns its `IdentifierInfo`.
  - Fix the comment in `getTokenSpellingEndLoc` that says non-literal lengths serialize as zero. It is stale since 940b46f9188a: `PropertiesBase.td` writes `getLength()` for every non-annotation token (read 2026-12-14). The zero-length branch now serves only tokens made without a length.
  - Fix the same sentence in `token_locations.h`.
  - Build `clang`, then run lit on `clang/test/Reflection clang/test/PCH/macro-token-locations.cpp clang/test/Modules/macro-token-locations.cppm`.
  - Commit `[clang] Token flags IsSlice and HasCompletionPoint; token lengths are serialized (stale comments)`.
- [ ] **Step 4: Spike B, uncommitted.** Only what the matrix needs:
  - `__slice` for a located token with valid offsets: the location, the length, the flag and the text. Left for Task 2: misuse notes, slices of slices, unlocated slices, `APValue::Profile`, serialization and the other reader sites.
  - `__id` of a located slice, with the candidate location rule. Left for Task 4: misuse notes and the unlocated case.
  - Add `void Parser::splitSliceIdentifiers(SmallVectorImpl<Token> &Toks, SourceRange Within);`. For each `tok::identifier` with `IsSlice`:
    1. peel its location while `isMacroArgExpansion` holds (`getImmediateSpellingLoc`);
    2. if the result is a file location outside scratch space and inside `SM.getFileLoc` of `Within` (an invalid `Within` means anywhere), set the location to `PP.SplitToken(Peeled, Tok.getLength())`;
    3. clear `IsSlice` on every token.

    Peeling first keeps both ends in one FileID, which `createTokenSplitLoc` asserts.
  - `relocateExpansionTokens` becomes a non-static member, `void relocateExpansionTokens(SmallVectorImpl<Token> &Toks, SourceRange Invocation)`, that calls `splitSliceIdentifiers(Toks, Invocation)` first.
    - This is a separate pass because the `Relocates` filter skips tokens inside the invocation, which is exactly where located identifiers are.
    - Update the callers: `ParseDeclMacroInvocation`, `ParseStmtMacroInvocation`, `ParseExpressionMacroExpansion`, `ParseMemInitMacroExpansion` and `ProcessTokenInjections`.
  - Build `clang clangd clang-check`. Nothing is committed yet.
- [ ] **Step 5: Acceptance matrix,** on the uncommitted spike, with the files in `$T/slice4-matrix/`.

  | Id | Case | Accepted when |
  |---|---|---|
  | M1 | `double f(double a) { return letter!(4qc, 1, 2); }` | clang: `L:C:{L:C-L:C+1}: error: use of undeclared identifier 'q'`, with C at `q`. Ordinary code prints this range (probe 2026-12-14). Under `--strict-whitespace` the caret line is one `^` under `q`. clangd: `bash cxx26/dev/clangd-replay/replay.sh build-llvm/bin/clangd <t.cpp> <steps.json> <flags>` on a scratch scenario (`run-all.sh` scans only `scenarios/*/`) gives `1:L:C-C+1:Use of undeclared identifier 'q' [related: In expansion of expression macro 'letter']`. |
  | M2 | `double counter = 1;` with `double g = piece!("countre", 1, 8);` and `double h = letter!(4countreX, 1, 8);` | Typo correction offers `counter`, as it does in ordinary code (probe 2026-12-14). The parseable fix-it is exactly `{L:C-L:C+7}:"counter"` or absent, and clangd's fix has the same range or is absent. The range never reaches past the slice (`countreX`). |
  | M3 | M1's output | Record whether `<scratch space>:N:M: note: expanded from here` follows. Reading predicts it will: `DiagnosticRenderer::emitMacroExpansions` stacks the split location, and `Lexer::getImmediateMacroNameForDiagnostics` returns empty for a scratch spelling. See the rule below the table. |
  | M4 | clangd consumers | Decided by reading on 2026-12-14 (and confirmed by the plan review), not by spike code. `renameWithinFile` drops a split: `isInMacroBody` holds, because a split's `ExpansionInfo` has both ends valid and so `isMacroBodyExpansion()` is true. `getHighlightableSpellingToken` returns `{}` for every non-argument macro location. Tasks 6 and 7 patch both. The spike only confirms that `SM.getImmediateExpansionRange(split)` is the char range `[slice begin, slice end)`, with a temporary `llvm::errs()` line deleted before Step 6. |
  | M5 | `build-llvm/bin/clang-check --syntax-tree-dump m5.cpp -- <probe flags>`. `m5.cpp` is error-free: `mkvar!("abc"); int use_abc = abc;` at namespace scope and `double f(double a, double c) { return letter!(4ac, 1, 2) * c; }`. Also run it on `matrix.cpp`. | `m5.cpp`: exit 0, a dump, and no assertion in `TreeBuilder::findToken` (see commit 71994407b402). `matrix.cpp`: no crash and no assertion; the only errors are M1's and M2's intended ones (exit 1 is expected). A guard of at most 20 lines in `BuildTree.cpp` is allowed; a larger change fails M5. |
  | M6 | A PCH and a module (copy the RUN lines of `clang/test/PCH/macro-token-locations.cpp` and `clang/test/Modules/macro-token-locations.cppm`). Each holds `letter`, plus `mkvar!("abc");` in a namespace that the module exports, so that a split made in the header or module is serialized. | Two checks. First, `letter` used in the user TU gives M1's line. Second, a conflicting user declaration of `abc` gives the same diagnostic as the baseline, a plain `int abc = 0;` in the header or module: compile that first and copy its lines. The baseline's note points at `abc`; the slice's note points at the header or module string's `a`. |
  | M7 | `#define ID(x) (x)` with `double k = ID(letter!(4aq, 2, 3));` (the slice ends at the argument's last byte) | The error is at `q` with `{L:C-L:C+1}`, and `createTokenSplitLoc` does not assert. |

  **M3 rule.** Suppress when all three hold:
  - a skip in `DiagnosticRenderer::emitMacroExpansions` for a frame whose expansion is a token split (`!isExpansionTokenRange()`, not a macro argument) spelled in scratch space;
  - the skip is at most 15 lines;
  - lit on `clang/test/Misc clang/test/Parser clang/test/SemaTemplate clang/test/Frontend clang/test/Preprocessor` passes unchanged. Today only `clang/test/Misc/diag-macro-backtrace.c` pins "expanded from here", and that pin is about `##`.

  Otherwise pin the note in Task 4. The skip, the `BuildTree.cpp` guard and the deletion of the `errs()` line are all part of the uncommitted spike. The gate runs check-clang either way.
- [ ] **Step 6: Decide.**
  - **Candidate** if M1, M2, M5, M6 and M7 are accepted. Commit every spike edit as B: `[clang] K5/K6 spike: minimal __slice and __id, identifiers split at injection`. B carries no test; Tasks 2 and 4 add them red-first (each lists its red cases under the candidate).
  - **Fallback** otherwise. Discard the spike edits (`git diff > $T/slice4-matrix/spike.diff` for the record, then `git checkout -- <the spike's files>`). Nothing is committed. Task 2 then builds `__slice` alone, and Task 4 builds `__id` with the fallback rule.
  - Post on #561:
    - each matrix Id with its output line;
    - the decision and M3's choice;
    - the commit that carries the spike (B), or "none, fallback" with the diff summary;
    - the baseline table.

    Slice 5 reads the decision there.

### Task 2: K5 `__slice` and `mapRecordTokenRange`

**Files:**
- Modify:
  - `libcxx/include/__meta/token_locations.h` (after `__token_end`) and the allowlist;
  - `ExprConstantMeta.cpp`: `macro_slice`, the new `tokenSourceIsSpelling`, `getTokenSpellingEndLoc`;
  - `Metafunction.h`, beside `mapRecordRange`;
  - `ExprConstant.cpp`: `VisitCXXBuiltinStringizeExpr`;
  - `clang/lib/AST/APValue.cpp`: `APValue::Profile`, the `TokenSequence` case;
  - `PropertiesBase.td`: the `TokenSequence` case.
- Create:
  - `clang/test/Reflection/expression-macro-slice.cpp`;
  - `libcxx/test/libcxx/meta/token_slice.{pass,verify}.cpp`;
  - `clang/test/PCH/macro-slices.cpp` with `Inputs/macro-slices.h`.

**Interfaces:**
- Produces, in `std::meta::__x`:

  ```cpp
  // A token standing for the bytes [__begin, __end) of stringize(__tok), quotes,
  // prefix and delimiters included. Located at __tok's location plus __begin
  // when __tok has its own source text, unlocated otherwise; stringize gives the
  // piece. Evaluation fails when __begin > __end, __end exceeds the spelling, or
  // __tok is an annotation (an interpolated value).
  consteval token __slice(token __tok, size_t __begin, size_t __end);
  ```

- Produces, in the evaluator:
  - **The token:** `tok::unknown` with `IsSlice` and `setLength(__end - __begin)`. `setSliceData` points at an `ASTContext` copy of the piece. `LeadingSpace` and `StartOfLine` are cleared.
  - **Its location:** `Loc.getLocWithOffset(__begin)` if `tokenSourceIsSpelling(Tok, SM)`; otherwise invalid.
  - **A slice of a slice** takes offsets relative to the outer slice's text.
  - **Flags.** In this slice a slice carries no flag except `IsSlice`, so `__is_completion(slice)` is false. Slice 5 changes this: it copies `HasCompletionPoint` onto slices of a completion string so that `__id` can mint from them, and it owns that propagation.
  - **Equality.** `APValue::Profile` (the `TokenSequence` case, which `tokens_equal` uses) adds a slice's text, as it does for literals. Today it would add only the kind, so every two slices would compare equal.
  - **Other spelling sites.** Run `git grep -n 'getLiteralData\|getIdentifierInfo' clang/lib/AST/ExprConstantMeta.cpp clang/lib/AST/ExprConstant.cpp clang/lib/AST/APValue.cpp clang/lib/AST/Reflection.cpp clang/lib/AST/ASTImporter.cpp clang/lib/Sema/SemaReflect.cpp`. Every site that reads token-sequence tokens gets a slice branch, or a comment explaining why a slice cannot reach it. Three are known:
    - `Reflection.cpp` `getTokenSpellingForPrinting` and `spellTokenSequence` (used by `TextNodeDumper`, `JSONNodeDumper`, `StmtPrinter`) print a slice's text; with the `getIdentifierInfo` guard alone it would print as empty. Test: the AST RUN of `expression-macro-slice.cpp` dumps a `constexpr` sequence holding the slice `bc` and checks `bc`.
    - `ASTImporter.cpp` (the `APValue::TokenSequence` case) copies a slice's text into the destination `ASTContext`, as `CreateTokenSequenceData` does for literals; today `PtrData` would dangle. Test: `clang/unittests/AST/ASTImporterTest.cpp` `ImportTokenSequenceWithSlice` imports a variable whose value holds a slice and checks that the imported text equals `bc` and lies in the destination context's memory.
    - `ExprConstant.cpp` `VisitCXXBuiltinStringizeExpr`: the slice branch comes before the `tok::unknown && getLength() == 1` branch, which reads the source.
  - **`IsBackslash` and `IsDollar`** (the parser lambdas in `ParseReflect.cpp`) read `getCharacterData(T.getLocation())` for any 1-byte `tok::unknown`. They return `false` for an `IsSlice` token, so an unlocated 1-byte slice never reaches an invalid location.
  - **`static bool tokenSourceIsSpelling(const Token &Tok, const SourceManager &SM)`:** true when the location is valid and the source bytes at `SM.getCharacterData(Loc)` equal the spelling. That is the spelling location, so macro arguments work. Also true for `HasCompletionPoint` tokens.
  - **`getTokenSpellingEndLoc`** returns `Begin + Length` for an `IsSlice` token, also when `Length == 0`. So `__token_begin` and `__token_end` bracket a slice, and an empty slice begins and ends at one position.
  - **`stringize(slice)`** gives the piece.
  - **Serialization:** `PropertiesBase.td` copies an `IsSlice` token's text as it does for literals. In the ReadHelper the slice branch goes before the `else { II = T.getIdentifierInfo(); }` arm. The Creator sets the flags first; it then tests `tokFlags[i] & Token::IsSlice` and calls `setSliceData` (which asserts the flag) only after that.
- Produces, in `Metafunction.h`:

  ```cpp
  /// mapRecordRange for tokens. Last ends at its peeled begin plus getLength()
  /// when it has Token::IsSlice (an empty slice ends where it begins), never at
  /// a re-lexed end; otherwise where mapRecordRange puts it. Refuses what
  /// mapRecordRange refuses.
  std::optional<CharSourceRange> mapRecordTokenRange(const SourceManager &SM,
                                                     const LangOptions &LangOpts,
                                                     const Token &First,
                                                     const Token &Last);
  ```

  - It validates with `mapRecordRange(SM, LangOpts, First.getLocation(), Last.getLocation())`.
  - For a slice `Last`, with `L = Last.getLocation()`, the end is `mapRecordRange(SM, LangOpts, L, L)->getBegin().getLocWithOffset(Last.getLength())`.
  - A slice never reaches `Lexer::getLocForEndOfToken`.

- [ ] **Step 1: Write the failing tests.** `expression-macro-slice.cpp` gets `-verify` and WHERE RUNs, using `at!`:
  - `at!("port", 1, 5)`: `warning: port` at `p`.
  - `at!(4ac, 1, 2)`: `a`, at `a`.
  - `at!(R"x(ab)x", 4, 6)`: `ab`.
  - `(0, 0)`: empty text at the token, and `static_assert(__token_end(s).line() == __token_begin(s).line() && __token_end(s).column() == __token_begin(s).column())` in the macro (`std::source_location` has no `operator==`).
  - `__slice(__slice(t, 1, 5), 1, 3)` on `"port"`: `or`, at `o`.
  - Inside `ID(...)` (`#define ID(x) (x)`): at the spelled `p`.
  - A slice of `std::meta::str_lit("port")` with `(1, 4)`: text `por`, and `__token_begin(s).line() == 0`.
  - Misuse:
    - `(3, 2)` and `(0, 7)` on `"port"`: `note: expected a reflection of a range within the token's spelling`;
    - `\(1)`, an annotation: `note: expected a reflection of a token with a spelling`.
  - Outside a macro: `constexpr auto s = mx::__slice((^^{ "abc" })[0], 1, 3); static_assert(std::string_view(std::meta::stringize(s)) == "bc");`.
  - Equality: for the slices `po` and `rt` of `"port"`, `(^^{} + po) == (^^{} + rt)` is false. Two slices `po` taken separately compare equal.
  - A slice has `!mx::__is_completion(s)`.
  - `token_slice.pass.cpp` holds the outside-macro asserts and `__token_begin(s).column() == __token_begin(t).column() + 1`. `token_slice.verify.cpp` holds the misuse notes.
  - PCH: `Inputs/macro-slices.h` holds `constexpr auto hdr_slice = mx::__slice((^^{ "abcd" })[0], 1, 3);`. The test asserts its text is `bc`, and that a macro warning at it prints `macro-slices.h:<line>:<col of b>: warning: bc`.
- [ ] **Step 2: Run them and see them fail.**
  - **(candidate)** Spike B already gives located slices, so these must be red: misuse notes, slices of slices, the unlocated `str_lit` slice, the empty slice's `__token_end`, equality, `__is_completion`, the AST print, the importer unit test and the PCH round trip. The located-slice warnings are green already; say so in the report.
  - **(fallback)** Every case is red: there is no `__slice` yet. This task builds `__slice` only; `__id` is Task 4's.
- [ ] **Step 3: Implement.** `mapRecordTokenRange` has no caller yet.
- [ ] **Step 4: Run** lit on `clang/test/Reflection clang/test/PCH clang/test/Modules/macro-token-locations.cppm`, and libc++ on `libcxx/test/libcxx/meta`.
- [ ] **Step 5: Commit** `[clang] K5: __slice, a token for part of a token's spelling`.

### Task 3: Records at slices; diagnostics, fix-its and roles on `mapRecordTokenRange`

**Files:**
- `ExprConstantMeta.cpp`:
  - `macro_located_diagnostic`, `makeMacroDiagnosticFixIt` and `macro_token_role`;
  - slice 2's `macro_refers_to` and `macro_hover`, and slice 3's `macro_link`: their `mapRecordRange(..., First->getLocation(), Last->getLocation())` becomes `mapRecordTokenRange(..., *First, *Last)`.
- `token_locations.h`: the `__role` and fix-it comments.
- Tests:
  - `expression-macro-slice.cpp`;
  - `macro-examples/g4-range-diagnostics.cpp` and `macro-examples/role-in-macro-argument.cpp`;
  - create `clang/test/Modules/macro-slices.cppm` with `Inputs/macro-slices-use.cpp`, and extend the PCH test.

**Interfaces:**
- Produces:
  - **Located diagnostics.**
    - The location is the first token's own.
    - The two-token form takes the range `mapRecordTokenRange(SM, LangOpts, First, Last)`.
    - The one-token form of a slice takes `mapRecordTokenRange(SM, LangOpts, S, S)`. For an empty slice that range is empty: `[L, L)`.
      - clang prints it as `{L:C-L:C}`, through slice 2's renderer fix.
      - clangd needs Task 5's `diagnosticRange` change: today `locationInRange` rejects an empty range and the fallback re-lexes at the location (the whole string, or a garbage token in mid-string).
    - A one-token whole token gets no range, so its output is unchanged.
    - Ranges inside pp macro arguments now print (#586 G4).
  - **Fix-its** go through `mapRecordTokenRange`.
    - `insert_after(t)` inserts at the range end. For `__slice(tok, 0, 0)` that is before `tok` (#575).
    - `replace` and `remove` use the pair. `__remove(__slice(prev, n, n), tok)`, with `n` the spelling size of `prev`, removes from `prev`'s end through `tok`; the gaps plan adopts it for #575.
    - Inside pp arguments, fix-its edit the spelled argument.
  - **Roles.** Both ends are mapped first. A refusal records nothing and returns `false`, so `#define F(a, b, c) roled2!(a c)` records nothing (#586).
    - With no slice at either end, the per-raw-token loop runs as today, giving rangeless remarks.
    - With a slice at either end, one `remark_macro_role` is emitted at the range begin with `PD << *Range`.
    - An empty slice records nothing and returns `false`.
  - **K3, K9 and K4** take slices through the same function.

- [ ] **Step 1: Write the failing tests.** `expression-macro-slice.cpp` gets three more RUNs:
  - WHERE (`-fdiagnostics-print-source-range-info`);
  - FIXIT (`-fdiagnostics-parseable-fixits`);
  - ROLE (`-Rmacro-role -Rmacro-record -fdiagnostics-print-source-range-info --implicit-check-not='remark: macro role'`).

  Write each `{L:C-L:C}` from the source layout. Cases:
  - **Diagnostics.**
    - `__error(__slice(t, 1, 5), "bad")` on `"port"` at column C gives `L:C+1:{L:C+1-L:C+5}: error: bad`.
    - The two-token form from a slice to a whole token spans to that token's end.
    - `__error(__slice(t, 0, 0), "e")` gives `L:C:{L:C-L:C}: error: e`.
    - `__error(t, "x")` on a whole token gives `L:C: error: x` with no `{`: the unchanged-output guard.
  - **Fix-its.**
    - `__insert_after(__slice(t, 0, 0), "FROM ")` gives `{L:C-L:C}:"FROM "`.
    - `__replace(s, s, "x")` on the `a` of `4ac` gives `{L:Ca-L:Ca+1}:"x"`.
    - `__remove(__slice(prev, n, n), t)` runs from `prev`'s end to `t`'s end.
  - **Roles.**
    - `__role(__slice(t, 1, 5), field, declaration)` gives `L:C+1:{L:C+1-L:C+5}: remark: macro role kind=6 modifiers=1 expansion=[[#]]`.
    - A whole-token role in the same macro prints without `{`.
    - An empty-slice role prints nothing, and the macro returns its `false`.
  - **K3 and K9 on a slice** give `remark: macro reference entity='lib::target' rename=1` and `remark: macro hover text=h`, each with `{L:C+1-L:C+5}`. Likewise K4: `__link(__slice(t, 1, 5), d)` gives `remark: macro link expansion=[[#]]` with the slice's range as its use range.
  - **Two expansions disagree, one failed** (slice 2's `dep`/`pick` pattern):
    - `N == 1` roles the slice `field`;
    - `N == 2` roles it `variable` and reports an error;
    - two remarks share one range, with kinds 6 and 0.
  - **PCH and module.** `slicer!` comes from `Inputs/macro-slices.h` and is exported by `macro-slices.cppm`. It roles `__slice(ts[0], 1, 3)` of the user's `"abcd"`. Both variants give `L:C+1:{L:C+1-L:C+3}: remark: macro role kind=6 modifiers=0 expansion=1`.
  - **#586 G4** (`g4-range-diagnostics.cpp`): `int b = ID(span3!(alpha + beta));` gives the error with the range of `alpha + beta`. Today there is no range.
  - **#586 arguments** (`role-in-macro-argument.cpp`): `#define F(a, b, c) roled2!(a c)` with `constexpr int across = F(x1, y1, z1);` gives no remark on that line, under the existing `--implicit-check-not` and positive lines. Today it gives five.
- [ ] **Step 2: Run them and see them fail.** `llvm-lit clang/test/Reflection` lists every changed output.
  - Only the two #586 lines and the fix-its that now appear inside pp arguments may change.
  - The existing `g4-range-diagnostics.cpp` lines `{23:16-23:28}` and `{25:16-25:28}` must stay. The two-token form moves from a token range to a char range ending at `getLocForEndOfToken(Last)`; with slice 2's renderer fix that prints the same exclusive end (28).
  - Any other change means a whole-token output moved: fix the code, not the test.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** lit on `clang/test/Reflection clang/test/PCH clang/test/Modules clang/test/CodeCompletion`, and libc++ on `libcxx/test/libcxx/meta libcxx/test/std/experimental/token-injection`.
- [ ] **Step 5: Commit** `[clang] Located diagnostics, fix-its and roles take slices and map through macro arguments (K5, #575, #586)`.

### Task 4: K6 `__id(slice)`

**Files:**
- `token_locations.h` and the allowlist.
- `ExprConstantMeta.cpp`: `macro_id`, and the new `makeLocatedIdentifier`.
- `ParseDeclCXX.cpp`: the `EvaluateInjectMembersAnnotation` loop in `ParseCXXMemberSpecification` calls `splitSliceIdentifiers(Toks, SourceRange())` (candidate).
- **(fallback)** `ParseReflect.cpp` is untouched; `makeLocatedIdentifier` carries the fallback rule.
- Create `clang/test/Reflection/expression-macro-located-identifier.cpp` from the scratch matrix files of Task 1. Extend the `macro-slices` PCH and module tests and `token_slice.pass.cpp`.

**Interfaces:**
- Produces:

  ```cpp
  // An identifier spelled as __piece's text and located at __piece: injected, it
  // is an ordinary identifier whose diagnostics, hover, navigation and rename are
  // at the slice. An unlocated slice gives an identifier at the call, as
  // std::meta::id does. Fails when the text is not one identifier or is a keyword.
  consteval token __id(token __piece);
  ```

- Produces the hook for slice 5:

  ```cpp
  /// The identifier for slice S, its text checked as std::meta::id checks it.
  static std::optional<Token> makeLocatedIdentifier(const Token &S,
                                                    SourceLocation CallLoc,
                                                    ASTContext &C);
  ```

  - `macro_id` evaluates the slice and calls `makeLocatedIdentifier`. Slice 5 adds its completion branch in `macro_id`, before that call.
  - A non-slice argument fails with `note: expected a reflection of a slice`.
- Produces the location rule:
  - **(candidate)** The identifier takes the slice's location and length, with `IsSlice` set.
    - `splitSliceIdentifiers` splits it when its peeled location lies inside the invocation.
    - Otherwise, as for a slice of the macro's own `^^{}` tokens, the flag is cleared and the token is relocated as generated code.
  - **(fallback)** The identifier takes the slice's location when `Lexer::MeasureTokenLength(peeled, SM, LangOpts) == Length`. Otherwise it takes `CallLoc`, today's behaviour, without the flag.
  - Either way, the `IdentifierInfo` is the one `std::meta::id` gives, so the same name finds the same entity.
  - `splitSliceIdentifiers` touches only `tok::identifier` tokens with `IsSlice`. Every other token inside the invocation, including the `tok::code_completion` token that slice 5 mints, is left exactly as `relocateExpansionTokens` leaves it today.

- [ ] **Step 1: Write the failing tests.** The new test file gets these RUNs:
  - `-verify`;
  - WHERE (`-fdiagnostics-print-source-range-info --strict-whitespace`, carets checked with `CHECK-NEXT`);
  - FIXIT;
  - AST (`-ast-dump -ast-dump-filter=<fn>`);
  - `clang-check --syntax-tree-dump`.

  Cases:
  - **M1.** After the error comes:
    - **(candidate, suppressed)** nothing before the Sema note;
    - **(candidate, pinned)** `<scratch space>:{{[0-9]+}}:{{[0-9]+}}: note: expanded from here`;
    - **(fallback)** the error itself sits at the invocation, as today.

    `note: in expansion of expression macro 'letter'` follows in every case (`BuildExpressionMacroExpansion` adds it when the expansion contains errors).
  - **Valid use.** `double f(double a, double c) { return letter!(4ac, 1, 2) * letter!(4ac, 2, 3); }` compiles. The AST shows `DeclRefExpr ... ParmVar ... 'a'` and `'c'`:
    - **(candidate)** at `<col:Ca>` and `<col:Cc>`;
    - **(fallback)** `c` at its letter, because the re-lex ends at the token end, and `a` at the macro (the documented limit).
  - **M2**, as recorded in Task 1.
  - **A string.** With `int name = 1;`:
    - `piece!("{name}", 2, 6)` compiles;
    - `piece!("{nmae}", 2, 6)` gives `use of undeclared identifier 'nmae'` at `n` with `{L:C-L:C+4}`, under both representations.
  - **Declaration.** `mkvar!("abc"); int use_abc = abc;` compiles. A second `mkvar!("abc");` gives `L:C: error: redefinition of 'abc'` at its `a`, and `L:C: note: previous definition is here` at the first. Neither has a range, as in ordinary code (probe 2026-12-14).
  - **M7.**
  - **Template.** A deferred `letter!(4ac, 1, 2)` in `template <class T> double tf(T a)` with `tf(1.0)` compiles. With `4qc` instead, `q` is reported once, with the instantiation note.
  - **Recovery.** `rec!(bad 4qc)` reports `__error` on `ts[0]` and recovers with `^^{ \(mx::__id(mx::__slice(ts[1], 1, 2))) }`. Both errors appear, the second at `q`.
  - **Misuse:** `__id` of a slice `a b`, of the keyword `int`, and of a non-slice token.
  - **PCH and module:** M6's two checks, completed under both representations.
  - **A bare slice injected** (`^^{ \(mx::__slice(ts[0], 1, 2)) }`): a parser error at the slice, never a crash.
  - **A bare unlocated 1-byte slice injected** (`__slice(std::meta::str_lit("$"), 1, 2)`, the text `$`): a parser error at the invocation, never a crash and never a read at an invalid location (`IsDollar`).
  - **(candidate)** The inject-members path (a `consteval` block injecting a member named by `__id`) and the `ProcessTokenInjections` path (a deferred statement macro) both place the identifier at the slice.
- [ ] **Step 2: Run them and see them fail.**
  - **(candidate)** Spike B already passes M1, M2, M7 and the valid uses, so these must be red: the misuse notes, the unlocated slice at the call, the inject-members path, the M3 pin or the suppression test, the PCH and module checks of the test file, and the bare-slice cases if they crash today. Report the matrix cases as green-on-arrival.
  - **(fallback)** Every `__id` case is red.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Fresh-process loop.** `for i in $(seq 25); do build-llvm/bin/llvm-lit -q clang/test/Reflection/expression-macro-located-identifier.cpp || echo FAIL $i; done` prints no FAIL.
- [ ] **Step 5: Run** lit on `clang/test/Reflection clang/test/PCH clang/test/Modules clang/test/Misc clang/test/Parser clang/test/CodeCompletion`, and libc++ on `libcxx/test/libcxx/meta libcxx/test/std/experimental/token-injection`.
- [ ] **Step 6: Commit** `[clang] K6: __id(slice) gives an identifier located at the slice`.

### Task 5: clangd: sub-token records, non-overlapping semantic tokens

**Files:**
- `clang-tools-extra/clangd/Diagnostics.h` (`MacroRoleRecord`) and `Diagnostics.cpp`: the role branch of `StoreDiags::HandleDiagnostic`, and `diagnosticRange`/`locationInRange`.
- `SemanticHighlighting.cpp`: `macroRoleRange`, slice 2's K3 colour step, and the new `splitContainingTokens`, called last in `getSemanticHighlightings`.
- Tests: `SemanticHighlightingTests.cpp`, `MacroRecordsTests.cpp`.

**Interfaces:**
- **`diagnosticRange`**: a char range with `Begin == End == Loc` in the main file is returned as an empty LSP range. Today `locationInRange` returns `L != R.getEnd() && ...`, so an empty range never matches and the code re-lexes at `Loc`. Non-empty ranges behave as today.
- `MacroRoleRecord` gains `SourceLocation End;`. It is set when the remark carries one char range in the main file (`Info.getNumRanges() == 1`), and holds that range's end.
- `macroRoleRange` returns `[Location, End)` as is when `End` is valid. Otherwise it snaps to the spelled token, as today.
- A K3 or K9 extent inside one spelled token is used unsnapped.
- `static std::vector<HighlightingToken> splitContainingTokens(std::vector<HighlightingToken> Tokens);` takes a sorted input:
  - A token that strictly contains others is replaced by its uncovered pieces, each keeping its kind and modifiers. Empty pieces are dropped.
  - Of two tokens that overlap without containment, the later one is dropped, with a `dlog`.
- **Precedence.**
  - Between tokens with the same range it is unchanged: role, then K3 kind, then AST.
  - Between a container and a token strictly inside it, the inner token wins inside its own range.
  - Today's role loop (`RolesByToken`) merges a role only into a token with an equal range, and pushes it as a new token otherwise. So a `regexp` role on a whole string and an AST field token inside it both reach `splitContainingTokens`, which gives the field its range.

- [ ] **Step 1: Write the failing tests.**
  - `SemanticHighlighting.MacroSliceRole`: `field`+`declaration` on `__slice(t, 1, 5)` of `"port"` gives exactly `port` as `Field` with `Declaration`. The quotes get no token.
  - `SemanticHighlighting.SubTokenSplitsContainer`: a whole-string `regexp` role plus a `keyword` slice gives three tokens (regexp, keyword, regexp) with exact ranges. Every `toSemanticTokens` delta is non-negative.
  - `SemanticHighlighting.PartialOverlapDropsLater`: roles on `[1,5)` and `[3,8)` of one string. The second is dropped.
  - `SemanticHighlighting.SliceRoleDisagree`: Task 3's `dep`/`pick` pair gives no token on the slice.
  - Extend slice 2's existing `MacroRecords.PreambleRecordsLost`: a slice role in `inc.h` reaches no record.
  - A K3 reference on a slice colours exactly the slice.
  - `DiagnosticsTest.EmptySliceRange` (in `DiagnosticsTests.cpp`), red first: `__error(__slice(t, 0, 0), "e")` on `"port"` gives a clangd diagnostic whose range starts and ends at the quote's position (today it covers the whole string). Every other `DiagnosticsTest.*` stays unchanged.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run:**
  - `ClangdTests --gtest_filter='SemanticHighlighting.*:MacroRecords.*:DiagnosticsTest.*'`;
  - clangd lit;
  - the replay, where every `semantic-tokens` pin passes unchanged.
- [ ] **Step 5: Commit** `[clangd] Sub-token roles and records; semantic tokens never overlap`.

### Task 6: clangd: located identifiers

**Files:**
- `MacroRecords.{h,cpp}`; `ParsedAST.cpp` (`ParsedAST::build` calls `collectLocatedIdentifiers` after the table is built).
- `SemanticHighlighting.cpp`: `HighlightingsBuilder::getRangeForSourceLocation`.
- `Hover.cpp`: `getHover`.
- `XRefs.cpp`: `locateSymbolAt`, `getDeclAtPositionWithRelations`, `ReferenceFinder` and `findDocumentHighlights`.
- `index/SymbolCollector.cpp`: refs.
- Create the replay scenario `located-identifiers/` (`t.cpp`, `flags` copied from `macro-records`, `steps.json`, `expect`).
- Tests: `MacroRecordsTests.cpp`, `HoverTests.cpp`, `XRefsTests.cpp`, `SemanticHighlightingTests.cpp`.

**Interfaces**, in `MacroRecordTable`:

```cpp
struct LocatedIdentifier {
  Extent Range;             // main-file offsets [Begin, End) of the slice
  const NamedDecl *Target;  // canonical decl declared or named; null when occurrences disagree
  bool IsDeclaration;
  bool InStringLiteral;     // the spelled token holding Range is a string literal
};
llvm::ArrayRef<LocatedIdentifier> locatedIdentifiers() const;     // by Range.Begin
/// The one containing Loc, or ending at Loc (cursor right after it); nullptr if none.
const LocatedIdentifier *locatedIdentifierAt(SourceLocation Loc, const SourceManager &SM) const;
/// The main-file char range of a located identifier's location, inside an
/// invocation extent. (candidate) Loc is a token split: !isExpansionTokenRange(),
/// not a macro argument, spelled in scratch space; the range is its immediate
/// expansion range. (fallback) Loc is a file location strictly inside a spelled
/// token; the range is [Loc, getLocForEndOfToken(Loc)).
std::optional<CharSourceRange> locatedIdentifierRange(SourceLocation Loc,
    const SourceManager &SM, const syntax::TokenBuffer &Tokens) const;
/// findExplicitReferences over MainFileDecls AND over every template
/// instantiation reachable from them (each specializations() of a function,
/// class or variable template), keeping references and declarations whose
/// NameLoc has a locatedIdentifierRange. Nothing when invocations() is empty.
void collectLocatedIdentifiers(llvm::ArrayRef<Decl *> MainFileDecls,
    const syntax::TokenBuffer &Tokens, const HeuristicResolver *Resolver);
```

**Disagreement rule.** One entry per `Range`. `Target == nullptr` when:
- the occurrences at the `Range` name different canonical targets; or
- the containing invocation (`invocationAt`) has more than one expansion and any of them has a status other than 0.

A single expansion with status 1 keeps the identifiers of its recovery (Task 4's `rec!` case), as slice 2's rule 3 does. (Not probed: that a deferred invocation's expansion exists only in the instantiations; the walk covers both cases.)

**Consumers.** Precedence is the K4 link (definition, document highlight and rename only, as slice 3 defines), then the K3 entity, then the located identifier, then SelectionTree.
- **`linkedDeclaration`** (slice 3) asks `locatedIdentifierAt(Def, SM)` after its K3 step and before SelectionTree. A located declaration with a target is the linked declaration. This is how `\k<year>` joins the `regex!` member that is declared at the group name, which SelectionTree cannot find inside a string.
- **Highlighting.** `getRangeForSourceLocation` asks `locatedIdentifierRange` first. Task 5's pass then splits the container.
- **Hover.** With a target: the target's hover, with `SymRange` set to the extent. With `Target == nullptr`: `std::nullopt`, with no fall-through.
- **Definition.** `locateSymbolAt` gives the target. A target whose own name is located (a `regex!` member) is reported at its slice.
- **References and document highlights** list located identifiers with their slice ranges. `ReferenceFinder` maps a located `NameLoc` through `locatedIdentifierRange`.
- **`getDeclAtPositionWithRelations`** gives `{{Target, {}}}`.
- **`SymbolCollector`** skips refs at a located identifier, because `getFileLoc` plus `MeasureTokenLength` would mis-measure them. The main file's references come from the AST.

- [ ] **Step 1: Write the failing tests** (`withReflectionOperator`, `useRealLibcxx`):
  - `MacroRecords.LocatedIdentifiers`: `int name = 1; int a = piece!("{name}", 2, 6);` gives one entry over `name`, with the target, `IsDeclaration == false` and `InStringLiteral == true`. `letter!(4ac, 1, 2)` gives `InStringLiteral == false`.
  - `MacroRecords.LocatedIdentifiersDeclaration`: `mkvar!("abc")` gives `IsDeclaration == true`.
  - (The `LocatedIdentifiers` suite lives in `MacroRecordsTests.cpp`.)
  - `LocatedIdentifiers.NonAsciiBefore` (RF1): `piece!("é{name}", 4, 8)`, where `é` is 2 bytes. Hover at `name` gives `Name == "name"`, and `SymRange.start.character` is the quote's character plus 3.
  - `LocatedIdentifiers.Duplicated` (RF2): `TWICE(piece!("{name}", 2, 6))` gives one entry, with the target.
  - `LocatedIdentifiers.Instantiated`: a deferred `piece!("{ab}", 2, 4)` in a function template instantiated once gives one entry with the target.
  - `LocatedIdentifiers.Disagree`: a deferred macro names `ab` in one of two namespaces, chosen by `N`, and one instantiation also reports an error. `Target == nullptr`, hover gives `std::nullopt`, and `locateSymbolAt` is empty.
  - `LocatedIdentifiers.CursorAtEnd` (RF5): hover at `{name^}` gives `name`.
  - `Hover.LocatedIdentifier`: `Name == "name"`, `Kind == Variable`.
  - `TokenSequenceNavigation.LocatedIdentifierDefinition`: the capture goes to `int name`, and `use_abc`'s `abc` goes to the 3-character slice in `"abc"`.
  - `TokenSequenceNavigation.LocatedIdentifierReferences`: `findReferences` at `int name` lists the declaration and the slice. Document highlight gives the same two.
  - `SemanticHighlighting.LocatedIdentifier`: the capture is `Variable` on exactly `name`. **(candidate)** `a` in `4ac` is `Parameter` on one character.
  - `SemanticHighlighting.RoleContainsLocatedIdentifier`: a macro roles its whole string `regexp` and declares a member from a slice of it. The result is regexp, then `Field` with `Declaration`, then regexp, with no overlap.
  - `TokenSequenceNavigation.LinkToLocatedDeclaration`: a macro declares `abc` from a slice of `"abc"` and links a slice of a second string to it. `linkedDeclaration` at the first slice is the variable, and definition from the second slice goes to the first.
  - Extend `MacroRecords.PreambleRecordsLost`: a located identifier in `inc.h` is absent.
  - Replay `located-identifiers`. `t.cpp` uses `letter`, `piece` and `mkvar`; write the coordinates from it.
    - **(candidate)** `semantic-tokens must-contain L:C:1:parameter` for `a` in `4ac`.
    - **(fallback)** `never-contain L:C:1:` for `a`, and `must-contain` of `c`'s token.
    - `hover-capture must-contain variable \`name\`` and `never-contain NOTHING`.
    - `definition-abc must-contain 1 results`, plus `must-contain` of the slice's `L:C`.
    - **(candidate)** `diagnostics must-contain` M1's clangd line.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement.** `collectLocatedIdentifiers` runs `findExplicitReferences(D, Callback, Resolver)` over `AST.getLocalTopLevelDecls()` and over the instantiations named above (`findExplicitReferences` uses a default `RecursiveASTVisitor`, which skips instantiations).
- [ ] **Step 4: Run:**
  - `ClangdTests --gtest_filter='MacroRecords.*:LocatedIdentifiers.*:Hover.*:TokenSequenceNavigation.*:SemanticHighlighting.*:FindReferences.*:HighlightsTest.*:SymbolCollector*'`;
  - clangd lit;
  - the replay, with one scenario more than Task 1 recorded.
- [ ] **Step 5: Commit** `[clangd] Located identifiers: hover, definition, references and highlighting inside tokens`.

### Task 7: Rename at located identifiers; replay prints edit ranges

**Files:**
- `refactor/Rename.cpp`:
  - `rename()`, beside slice 2's K3 check and before `spelledIdentifierTouching`;
  - `renameWithinFile`;
  - the rule-3 scan and `findMacroInvocationTokenInText`;
  - `renameOutsideFile`.
- `MacroRecords.cpp`: `unprovenOccurrences` covers string-literal tokens.
- `cxx26/dev/clangd-replay/run.lua`: the `textDocument/rename` and location-array branches of `run_step`.
- Tests: `RenameTests.cpp` and the replay.

**Interfaces.** These extend slice 2's rule. Reasons are exact strings, passed to `macroRenameError`.
- **A. Rename started at a located identifier.**
  - In a string literal, with a target: rename the target.
  - In any other token: refuse with `the name is inside the token 'SPELLING'`. `SPELLING` is the containing spelled token, cut to 32 bytes plus `...`.
  - With `Target == nullptr`: refuse with `the records at the token disagree`.
- **B. Renaming D: each located identifier whose target is D.**
  - In a string-literal token whose bytes at the range equal the old name: edit exactly the range.
  - In another token: refuse the whole rename with A's reason at that location.
  - With different bytes: refuse with `the token's spelling differs from 'NAME'`.
- **C. Main-file scan inside strings** (this extends rule 3).
  - Scanned: string-literal tokens inside an invocation extent that contain the old name bounded by non-identifier characters.
  - Proven: an occurrence covered by a located identifier (edited only if its target is D), or by an agreeing K3 or K4 record.
  - Otherwise slice 2's invocation rules and reasons decide. Status 0 with no truncation counts as proven and is not edited: it is text.
- **D. Other files.**
  - `findMacroInvocationTokenInText` also scans string-literal tokens inside invocation extents, with C's bounded match. Such an occurrence refuses with `the invocation is in another file`.
  - Index ranges inside a string-literal token are dropped before `adjustRenameRanges`, so "Index results don't match the content of file" is not raised for them.
- **E. Harness.** `run.lua` prints each rename edit as `L:C-L:C=>newText` and each location as `L:C-L:C` (1-based, end exclusive). The `N edits` and `N results` items are unchanged.

- [ ] **Step 1: Refusal audit.** List every `RenameTests.cpp` expectation whose old name appears inside a string literal in an invocation. Report any that would flip before Step 4.
- [ ] **Step 2: Replay audit.** Find every `expect` step whose request is rename, definition, references or documentHighlight.
  - A `must-contain L:C` still matches, as a prefix.
  - A `never-contain` that could now match an end position is rewritten to the `| L:C-` form. List each rewrite.
- [ ] **Step 3: Write the failing tests.**
  - `RenameTest.LocatedIdentifierInString`: `int name = 1; int a = piece!("{name}", 2, 6);` renamed to `who`, from the declaration and from inside the string. Two edits: the declaration, and exactly `name` (4 characters, `newText == "who"`).
  - `RenameTest.LocatedIdentifierInRawString`: the same with `R"({name})"` and offsets `(4, 8)`.
  - `RenameTest.LocatedIdentifierInNumberRefuses`: renaming the parameter `a` of `f(double a) { return letter!(4ac, 1, 2); }` refuses. The message has `macro invocation would not be updated`, the file, the `L:C` of the `a` in `4ac`, and `(the name is inside the token '4ac')`. Starting from inside `4ac` gives the same refusal.
    - **(fallback)** `a` has no position. Pin what slice 2's rule-3 scan already decides for an identifier inside a non-string token, and note the limit.
  - `RenameTest.LocatedIdentifierTwice` (RF2): `TWICE` gives one edit in the string.
  - `RenameTest.LocatedIdentifierBrokenInvocationRefuses` (RF4): `piece_bad!("{name}", 2, 6)` reports `__error` and returns `^^{ 0 }`, with no `__id` call, so no located identifier exists. The rename refuses at the string's `name` with `(the invocation reported an error and the token has no record)`.
  - `RenameTest.StringTextInExpandedInvocation`: `ignore!("hello name")` (status 0) gives one edit, the declaration.
  - `RenameTest.LocatedMemberWithLinkCompiles` (RF3, generic form): a macro declares `abc` from a slice of `"abc"` and links a slice of `"abc"` in a second string to it, followed by `int use = abc;`.
    - Renaming at `use` to `xyz` gives three edits: both strings and the use.
    - Applying the edits and rebuilding the `TestTU` gives no diagnostics.
  - `CrossFileRenameTests.LocatedIdentifierInOtherFileRefuses`: `b.cc` holds `int u = piece!("{name}", 2, 6);` for a variable declared in a header. The rename refuses with `(the invocation is in another file)`.
  - Replay `located-identifiers`:
    - `rename-capture`: `must-contain 2 edits`, plus `must-contain L:C-L:C=>who` for each edit;
    - **(candidate)** `rename-in-number`: `must-contain the name is inside the token '4ac'`, `never-contain edits`.
- [ ] **Step 4: Run them and see them fail; then implement A to E.**
- [ ] **Step 5: Run:**
  - `ClangdTests --gtest_filter='RenameTest.*:CrossFileRenameTests.*'`;
  - clangd lit;
  - the full replay.
- [ ] **Step 6: Commit** `[clangd] Rename at located identifiers: edits inside strings, refused inside other tokens; replay prints edit ranges`. If Step 2 rewrote expectations, the `run.lua` change gets its own commit: `[clangd] Replay prints rename and location ranges`.

### Task 8: `macro_kit` offsets, `format!` and `println!`

**Files:**
- `cxx26/examples/macros/include/macro_kit.h`.
- `format.h`:
  - `read_format_string`, `report_error`, `report_string_error`, `resolve`, `field`, `rewrite`, `report_unmatched`, `capture`;
  - the roles;
  - the header comment ("Errors are located at the string literal ...", about lines 24-26).
- Tests:
  - `macro-examples/format.cpp`;
  - replay `example-format`;
  - libc++ `token-injection/examples/{format.pass,macro-kit.pass}.cpp`, unchanged.

**Interfaces:**
- Produces, in `macro_kit.h`:

  ```cpp
  // A string literal's value and, per value byte, the spelling offset it came
  // from; at[value.size()] is the offset of the closing quote (of ")delim" for a
  // raw string). nullopt as string_value.
  struct decoded_string { std::string value; std::vector<std::size_t> at; };
  consteval std::optional<decoded_string> decode_string(std::meta::token t);
  // The slice of t's spelling holding value bytes [b, e).
  consteval std::meta::token value_slice(std::meta::token t, const decoded_string& d,
                                         std::size_t b, std::size_t e);
  // mx::__id(value_slice(t, d, b, e)) when that slice's spelling equals
  // d.value.substr(b, e - b) (no escape inside); std::meta::id of the text otherwise.
  consteval std::meta::token located_id(std::meta::token t, const decoded_string& d,
                                        std::size_t b, std::size_t e);
  ```

  `string_value(t)` becomes `decode_string(t)->value`, with unchanged behaviour.
- Produces, in `format!`:
  - an unmatched `{` or `}`: an error at the brace, with the fix-it `__insert_after(value_slice(b, b), "{")` (or `"}"`);
  - an invalid name, an index out of range, or a member of a named argument: an error at the name or index;
  - a capture `{a.b}`: `located_id` per segment, with generated dots;
  - a named-argument use `{kind}`: `__link(value_slice, <named-argument token>)` and `__role(value_slice, parameter)`;
  - `{`, `}` and `:spec`: the `operator` role;
  - `{0}`: the `number` role;
  - escaped `{{` and `}}`: no role.

  Unchanged: the unused-argument warnings with their `__remove` fix-its, and "format! expects a string literal first". `requote_` goes once nothing uses it.

- [ ] **Step 1: Write the failing tests** in `format.cpp` (columns checked against the file on 2026-12-14).
  - WHERE:
    - `29:27: error: unmatched '{' in format string` becomes `29:30:{29:30-29:31}`;
    - `31:25` becomes `31:27:{31:27-31:29}` (`1x`);
    - `32:29` becomes `32:31:{32:31-32:32}`.
  - FIXIT:
    - `{29:27-29:34}:"\"a {{[{][{]}} b\""` becomes `29:30` with `{29:30-29:30}:"{"`;
    - line 30 becomes `{30:31-30:31}:"}"`;
    - line 36 (raw) becomes `{36:30-36:30}:"{"`;
    - line 37 (`"tab\t} b"`; the `}` is at spelling column 36) becomes `{37:36-37:36}:"}"`.
  - FAILROLE: `76:23` becomes `format.cpp:76:26: error: unmatched '{' in format string`. The `76:32` role stays.
  - ROLE: new lines with ranges for the braces, specs and indices of lines 66-71, under the existing `--implicit-check-not`.
  - AST: the capture `DeclRefExpr`s of `greeting` gain their string columns.
  - New cases:
    - `int name = 1; auto u = format!("{nmae}");` gives `use of undeclared identifier 'nmae'` at `n` with `{L:C-L:C+4}`. There is no suggestion: the name is too short.
    - `int counter = 1; auto v = format!("{countre}");` gives `use of undeclared identifier 'countre'; did you mean 'counter'?` at `c` with `{L:C-L:C+7}`. The fix-it is `{L:C-L:C+7}:"counter"`, or absent as M2 recorded.
    - (RF1) `format!("é {nmae}")` gives the error at byte column C, counting `é` as 2.
    - `format!("\t{nmae}")` gives the error at the spelling column of `n`.
    - `format!("{na\x6De}")` compiles. Its capture has no string position: the AST shows it at the macro.
  - Replay `example-format` (request columns 0-based):
    - `diagnostics must-contain 1:6:23-24:Unmatched '{' in format string (fix available)`.
    - `quickfix-brace` requests at 6:22:
      - `must-contain insert '{'` and `must-contain 6:23-6:23=>{`;
      - `never-contain 6:20-6:27` and `never-contain change '"a { b"'`.
    - `hover-capture` at 5:20: `must-contain variable \`name\``, `never-contain NOTHING`.
    - `definition-capture` at 5:20: `must-contain 3:13-3:17`.
    - `definition-named` at 5:43 (`{kind}`): `must-contain 5:52-5:56`.
    - `rename-name` at 3:12 to `who`: `must-contain 2 edits`, `3:13-3:17=>who` and `5:21-5:25=>who`.
    - `semantic-tokens`: `must-contain 5:20:1:operator`, `5:21:4:variable` and `5:44:4:parameter`, with `never-contain 5:19:31:`.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run:**
  - the `macro-examples` dir;
  - libc++ `token-injection/examples`;
  - the examples build with ctest;
  - the full replay.
- [ ] **Step 5: Commit** `[examples] format! and println!: errors at the character, captures are located identifiers`.

### Task 9: `regex!`

**Files:**
- `regex.h`:
  - `parser::report` and `syntax_error`, which now take value offsets;
  - `register_name`, `parse_group` (which saves the `(` offset), `parse_escape` and `resolve_refs`;
  - `fix_for_corrected` and `respell`, which go;
  - `expansion_of`, `compile()`, and the header comment (about lines 33-36).
- Tests:
  - `macro-examples/regex.cpp`;
  - replay `example-regex`;
  - libc++ `examples/regex.pass.cpp`, unchanged.

**Interfaces:**
- Consumes: Task 8's `macro_kit` functions, and slice 3's `__link`.
- Produces: every error at its character, through `value_slice`.
  - An unbalanced `)`: at it.
  - An unclosed `(`: as the spec says, the error is at the end of the pattern (the empty slice before the closing quote), with `note: '(' opened here` at the `(`. Task 5's `diagnosticRange` change draws the empty range in clangd.
  - Nothing to repeat: at the quantifier.
  - A bad escape: at its 2 bytes.
  - `{` repeat errors: at the braces.
  - An out-of-order range: at it.
  - A duplicate name: at the second, with `note: first defined here`.
  - An unknown name: at the name in `\k<...>`.
- The `\k<yeer>` fix-it replaces only the name.
- Each group declares `::std::string_view \(macro_kit::located_id(at_, d, b, e));`.
- `\k<name>` gets `__link(name in \k, name in the group)`.
- Roles: the whole-token `regexp` stays, and escapes get `keyword` on their slices. Group names are coloured by the AST, through Tasks 5 and 6.

- [ ] **Step 1: Write the failing tests** in `regex.cpp` (columns checked 2026-12-14).
  - WHERE:
    - `26:26` becomes `26:30:{26:30-26:30}`, plus `26:27:{26:27-26:28}: note: '(' opened here`;
    - `27:23` becomes `27:24:{27:24-27:25}`;
    - `28:30` becomes `28:33:{28:33-28:35}`;
    - `29:25` becomes `29:38:{29:38-29:39}`, with `note: first defined here` at `29:31:{29:31-29:32}`;
    - `30:24` becomes `30:40:{30:40-30:44}`.
  - FIXIT: `{30:24-30:47}:...` becomes `{30:40-30:44}:"year"`.
  - FIXMORE: line 66 (escaped) becomes `{66:45-66:49}:"year"`. Line 67 gets one fix-it per name; pin each after checking that its range is the name.
  - `-verify` gains the `first defined here` and `'(' opened here` notes.
  - ROLE: the `kind=26` lines stay, and the escapes of lines 73 and 76 gain `kind=24` lines with ranges.
  - AST: each `FieldDecl` of `first_date` gets its pattern column. This is the lit evidence that members are located; member typo correction does not fire in this clang (`s.yer` gets no suggestion, probe 2026-12-14), so no `did you mean` case exists.
  - Replay `example-regex` (line 5 has two leading spaces, so `R` is at 19).
    - `semantic-tokens`: the pin `5:19:49:regexp` is replaced by `must-contain` of:
      - `5:19:6:regexp`, `5:25:4:property`, `5:29:1:regexp`, `5:30:2:keyword`, `5:32:8:regexp`;
      - `5:40:5:property`, `5:45:1:regexp`, `5:46:2:keyword`, `5:48:8:regexp`;
      - `5:56:3:property`, `5:59:1:regexp`, `5:60:2:keyword`, `5:62:6:regexp`.

      Add `never-contain 5:19:49:`. Lines 10 and 12 get the same treatment, with each piece pinned from the run after checking its column.
    - `definition-year` at 6:14: `must-contain 1 results`, `must-contain 5:25-5:29`.
    - RF3 gets its own scenario, `example-regex-rename/`, because `example-regex` line 9 is a failed invocation whose string holds `year` with no record, and rule C would refuse. Its `t.cpp` is lines 1-3 of `example-regex` (the includes), then line 4 `auto again = regex!(R"((?<year>a)\k<year>)").match("aa"); auto z = again->year;`; `flags` is copied. Step `rename-year` renames at 4:26 to `yr`:
      - `must-contain 3 edits`, `4:27-4:31=>yr`, `4:37-4:41=>yr` and `4:75-4:79=>yr`.
      - The compile check is Step 4's shell step. `run.lua` has no compile step; the generic form is Task 7's `RenameTest.LocatedMemberWithLinkCompiles`.
    - `diagnostics must-contain 1:9:36-40:Unknown group name 'yeer'; did you mean 'year'? (fix available)`.
    - `quickfix-name` requests at 9:35: `must-contain 9:36-9:40=>year`, `never-contain 9:20-9:43`.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run:**
  - RF3's compile:
    1. copy `scenarios/example-regex-rename/t.cpp` to a scratch file under `$T`;
    2. apply the three `=>yr` edits that the replay printed (`sed` on line 4, at the printed columns);
    3. run `build-llvm/bin/clang++ $(cat scenarios/example-regex-rename/flags) -fsyntax-only <copy>`;
    4. expect exit 0, plus a canary that fails (`auto z2 = again->year;` appended).
  - the `macro-examples` dir;
  - libc++ `examples/regex.pass.cpp`;
  - the examples build with ctest;
  - the full replay.
- [ ] **Step 5: Commit** `[examples] regex!: errors at the character, group members declared in the pattern, \k<name> linked`.

### Task 10: `json!`, `tex!`, and `sql!`'s insert-before (#575)

**Files:**
- `json.h`: `read_key`, `declare_member`, and the header comment (about lines 36-38).
- `tex.h`:
  - `lexeme` gains `std::size_t begin, end;`, its bytes in its token;
  - `lex_word` makes one located identifier per occurrence, so `made_letter` and the `made_`/`have_` cache go;
  - `push_number`, `fail()`, `unexpected()` and `recovery()`;
  - the header comment (lines 29-33).
- `sql.h`: the missing-`FROM` fix-it.
- Tests:
  - `macro-examples/{json,json-pch,tex,sql}.cpp`;
  - replay `example-json`, `example-tex` and `example-sql`;
  - libc++ `examples/{json,tex,sql}.pass.cpp`, unchanged.

**Interfaces:**
- **`json!`.**
  - A key whose text is its member name declares the member with `located_id(key, d, 0, n)`, and roles the contents slice `field`+`declaration`.
  - A mapped or escaped key keeps `std::meta::id` and the whole-token role.
  - Key errors (duplicate, unusable name, two keys mapping to one member) and their notes sit on the contents.
- **`tex!`.**
  - A letter inside a token is `mx::__id(mx::__slice(t_[i], pos, pos + 1))`, one per occurrence.
  - The `4` of `4ac` gets `number` on its slice.
  - Errors inside a token sit on the lexeme's slice, such as the `_` of `x_` or the sign of `2e+3`.
  - The recovery includes split letters.
  - **(fallback)** A letter whose re-lex runs past it, such as the `a` of `4ac`, has no position: a documented limit.
- **`sql!`.** `error(..., mx::__insert_after(mx::__slice(t_[pos_], 0, 0), "FROM "))` replaces the insert after `t_[pos_ - 1]`.

- [ ] **Step 1: Write the failing tests** (columns checked 2026-12-14).
  - `json.cpp` WHERE:
    - `25:27` becomes `25:28:{25:28-25:29}`, with its note at `25:20:{25:20-25:21}`;
    - `29:25` becomes `29:26:{29:26-29:29}`;
    - `30:37` becomes `30:38:{30:38-30:41}`, with its note at `30:28:{30:28-30:31}`.
  - `json.cpp` ROLE and FAILROLE: plain keys move one column right and gain ranges, so 68:22 and 68:30 become 68:23 and 68:31. Mapped keys keep their whole-token lines.
  - `json.cpp` AST: `FieldDecl ... port` gets the key's contents column.
  - `json-pch.cpp`: the key lines `20:19` and `20:27` move the same way. `20:24` is the `kind=25` number role on `1` and stays.
  - New `json.cpp` case: the escaped key `"p\x6Frt"` declares `port`, with no position (the AST RUN shows it at the macro).
  - `tex.cpp`:
    - `double f(double a, double c) { return tex!(4qc); }` gives `use of undeclared identifier 'q'` at `q` with `{L:C-L:C+1}`. **(fallback)** The error stays at the invocation, as today.
    - `tex!(x_)` on line 49 gives `49:32:{49:32-49:33}`.
    - VARAST: the `DeclRefExpr`s of split letters carry their columns.
    - ROLE: the `4` gets `kind=25` with `{L:C-L:C+1}`.
    - RECOVER: a located error plus an undeclared split letter reports the letter.
  - Replay `example-tex`:
    - `hover-split-a` (6:48) flips to `must-contain param \`a\`` and `never-contain NOTHING`. **(fallback)** It stays pinned, and a new `hover-split-c` at 6:49 expects `param \`c\``.
    - The diagnostics line `1:11:38-41:Use of undeclared identifier 'q' [related: In expansion of expression macro 'tex']` becomes `1:11:44-45:` with the same text, plus `never-contain 1:11:38-41:Use of undeclared`. This holds under both representations: `q` ends its token `4q`, so the fallback's re-lex check keeps it.
    - `semantic-tokens must-contain 6:48:1:number`, `6:49:1:parameter` (candidate only) and `6:50:1:parameter`.
  - Replay `example-json`:
    - Every plain-key pin moves to the key's contents, each with a `never-contain` of the old item. Examples: `6:20:6:property:declaration` becomes `6:21:4:...`; `8:19:3` and `8:27:3` become `8:20:1` and `8:28:1`; line 11's `11:26:3` becomes `11:27:1`. The pins on lines 12 and 13 are numbers and stay. Compute each from `t.cpp`.
    - `6:109:14` (`content-type`) is unchanged.
    - Append line 14, `int p = cfg.port;`:
      - `definition-port` at 14:12 gives `must-contain 6:21-6:25`;
      - `rename-port` to `prt` gives `must-contain 2 edits`, `6:21-6:25=>prt` and `14:13-14:17=>prt`.
  - `sql.cpp` FIXIT: `{47:40-47:40}:" FROM"` becomes `{47:41-47:41}:"FROM "`. The WHERE line `47:41` is unchanged. The replay `example-sql` follows, if it pins that fix.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run:**
  - the `macro-examples` dir;
  - libc++ `token-injection/examples`;
  - the examples build with ctest;
  - the full replay.
- [ ] **Step 5: Commit** `[examples] json! keys declare their members, tex! letters are located; sql! inserts FROM before the table (#575)`.

### Task 11: Docs, gate, editor check, cost, close

**Files:**
- `clang/docs/LanguageExtensions.rst`, section "Macro diagnostics and editor roles (fork extension)".
- `cxx26/examples/macros/README.md`.
- The allowlist, if the audit asks.

- [ ] **Step 1: Docs.**
  - **LanguageExtensions:**
    - `__slice`: offsets, source text, misuse, `stringize`, `__token_begin` and `__token_end`;
    - `__id`: the chosen location rule, the identifier check, the limits;
    - slices in diagnostics, fix-its (insert-before, removal from an empty slice), roles and records;
    - clangd: located identifiers before SelectionTree, rename in strings, refusal in other tokens and in other files.
  - **README:**
    - remove the K5/K6 limit text (about lines 70-73) and the per-example items it fixes (lines 27-32);
    - #575: insert-before is done (`sql!`); removal is expressible and left to the gaps plan;
    - #576: K6 covers user slices; mapped `json!` keys and dashed `args!` flags still land in the header;
    - **(fallback)** "letters inside a numeric token (`a` in `4ac`) have no position";
    - update the K→issue sentence.
- [ ] **Step 2: Gate,** on the last commit. Stop at the first failure, and record each result.
  1. `nice ninja -C build-llvm -j6`
  2. `nice ninja -C build-llvm -j6 clang-test-depends ClangUnitTests ClangdTests`
  3. `cxx26/dev/testrun.sh check-clang`, which covers M3's renderer change
  4. ClangdTests (all)
  5. clangd lit
  6. libc++ `token-injection` and `libcxx/test/libcxx/meta` at c++29, with the cache wiped
  7. the full replay
  8. `ninja -C build-examples -t clean`, then the examples build with ctest
- [ ] **Step 3: Vocabulary audit.**
  - Assemble the include dir as in slice 1.
  - Clone the `n5050` draft (`--depth 1`) into scratch.
  - Run `python3 -I libcxx/utils/vocabulary_audit.py --draft <draft> --sd6 libcxx/utils/sd6_lib_macros.txt --allow libcxx/utils/vocabulary_allowlist.txt --clang build-llvm/bin/clang++ --include <dir>`, and expect `0 unexplained entries`.
- [ ] **Step 4: Neovim.** Run `cxx26/dev/nvim-check/run.sh` on the scenarios' `t.cpp` files, and grep for:
  - `example-regex`: `TOKEN 5:25:4:property`, and no `TOKEN 5:19:49:`;
  - `example-format`: `TOKEN 5:21:4:variable`;
  - `example-json`: `TOKEN 6:21:4:property`;
  - `example-tex`: `TOKEN 6:50:1:parameter` and the line-11 `DIAG` at column 44; **(candidate)** also `TOKEN 6:49:1:parameter`.

  `LEGEND` is unchanged.
- [ ] **Step 5: Cost.**
  - **SLoc entries.** Re-run Task 1 Step 2, and report the change per example in local SLocEntries and in SLoc address space.
    - **(candidate)** About one entry per injected located identifier is expected.
    - Growth over 2% of the address space gets an issue before the close.
  - **clangd.** Run `cxx26/dev/macro-examples/measure-clangd.sh build-llvm/bin/clangd <ex> <n>` for `format 100`, `regex 20`, `json 300` and `tex 200`.
    - Also run `html 300`, a file with no located identifiers: `collectLocatedIdentifiers` must cost nothing there.
    - Compare with the #560 closing table. A delta over 1 s gets an issue before the close.
- [ ] **Step 6: Prune** `Output/` under `build-llvm/tools/clang/test` and `build-libcxx/libcxx/test`.
- [ ] **Step 7: Close,** after advisor validation.
  - Push `cxx29`, and check that `git ls-remote` equals HEAD.
  - Then, chained with `&&`:
    1. tick #561's checklist;
    2. comment on #561 with the ruling and matrix (link the Task 1 comment), the gate table, the Neovim results, the cost tables, and every ruling of this plan;
    3. comment on #575: insert-before done in `<sha>`; removal expressible as `__remove(__slice(prev, n, n), tok)` and left to the gaps plan;
    4. comment on #576: the K6 part done; the rest stays in the gaps plan;
    5. close #561;
    6. tick slice 4 on #565.

---

## Coverage

| Item | Where |
|---|---|
| Drift check against slices 2 and 3 | T1 S1 |
| `IsSlice` and `HasCompletionPoint` in one edit; the stale "lengths serialize as zero" comments | T1 S3 (commit A) |
| Spike M1-M7, the decision, the commit that carries the spike | T1 S4-S6 (B committed only for the candidate) |
| K5 `__slice`: offsets, text, misuse, unlocated slices, slice of a slice, PCH | T2 |
| `mapRecordTokenRange`; diagnostics, fix-its, roles and K3/K9/K4 at slices | T2, T3 |
| #586: G4 range in a pp argument; role across non-adjacent arguments | T3 |
| #575 insert-before (empty slice); removal made expressible | T3 (API), T10 (`sql!`); adoption in the gaps plan |
| K6 `__id`, split at injection or by the fallback rule; #576 for user slices | T1, T4 |
| "Expanded from here" note; typo fix-it; syntax-tree assert; PCH/module; K6 in a pp argument | T1 (M3, M2, M5, M6, M7), T4 |
| clangd sub-token records; non-overlapping tokens | T5 |
| `locatedIdentifiers()` and its consumers | T6 |
| Rename in strings; refusal in other tokens (owner); other-file scan in strings | T7 |
| Replay prints rename `newText` with start and end, and location ends | T7 |
| `format!`/`println!` | T8 |
| `regex!` | T9 |
| `json!` and `tex!` | T10 |
| Record-kind tests: disagree, PCH, module, preamble | T3+T5 (slice roles), T4+T6 (located identifiers) |
| Review Focus 1-5 | T6+T8 / T6+T7 / T9 / T7 / T6 |
| Docs, gate with check-clang, vocabulary, Neovim, cost (SLoc entries, clangd), close | T11 |
| Mapped `json!` keys, dashed `args!` flags, escaped names without position | Deviations (documented limits) |
