# Macro example suite, slice 5 - Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Completion inside a string literal of an expression macro's raw argument (K7). The macro receives the whole literal and the cursor offset. It can hand C++ completion a token inside the string, so `format!("{na|}")` completes names in scope. Two completion gaps found while planning are fixed along the way: #569 (lookaheads complete in the wrong context) and #572 (completion right after an invocation).

**Architecture** (mechanism (a), decided: ledger R10):
- In C++29 completion runs, the lexer lexes a string literal that contains the completion point whole, and flags it `Token::HasCompletionPoint`.
- Outside raw arguments, the parser restores natural-language completion for such strings.
- `ParseMacroRawArgument` hands the macro the literal without the NUL. With `__completion_offset` and slice 4's `__slice`/`__id`, the macro mints a completion token inside the string and injects it, so C++ completion runs in the expansion.
- `format!` uses this. `regex!` keeps no completion (spec).

**Tech Stack:** C++29 fork (P4380 expression macros, P2996), `<__meta/token_locations.h>` (`std::meta::__x`), clang Lex/Parse/constant evaluator, clangd code completion, lit + FileCheck, `c-index-test`, libc++ lit, ClangdTests, the clangd replay harness (Neovim + blink).

**Spec:** `cxx26/dev/macro-examples/macro-examples-design.md` (approved 2026-12-13). The parts used:
- the K7 row;
- `format!`'s editor line;
- the `regex!` section (no completion in the pattern);
- "Completion while typing";
- the non-goal "no completion in dependent invocations";
- "Evidence per slice".

The meta-plan's "K7 criteria" and "Lexer side" are replaced by mechanism (a), as recorded in "Deviations". Slice 4's plan (`slice-4-plan.md`) provides `__slice`, `__id`, `macro_id`/`makeLocatedIdentifier`, `Token::IsSlice = 0x2000` and `Token::HasCompletionPoint = 0x4000`.

**Issues:** slice 5 #562 (this plan), epic #565, the gaps-plan issue #594. Folded gap issues: #572 (Task 4), #569 (Task 5). Gaps found go to #562 as comments.

Execution: subagent-driven (owner's choice for slice 1).

## Global Constraints

- **Scratch.** `T` = the executor's job scratch directory (never inside the repo). Scratch files, probes and logs go under `$T/...`.
- **C++29 only.** Every K7 change is gated by `LangOpts.CPlusPlus29`, and other modes stay byte-identical. The one exception is #569's fix to the fork's CWG1771 lookahead (Task 5), which applies in every mode. Tests use `-std=c++29`, except the `-std=c++26` RUNs that prove this.
- **New names:**
  - `std::meta::__x::__completion_offset`. It is declared only in `<__meta/token_locations.h>` and not exported by `<meta>` or `import std;`.
  - `Preprocessor::getCompletionStringLoc()` / `setCompletionStringLoc(SourceLocation)`.
  - `MetaActions::getCodeCompletionLoc()`.
  - `__metafn_completion_offset`, appended after the last id present when the task runs, with the evaluator table entry at the same position.
  - `Token::HasCompletionPoint` (0x4000) comes from slice 4's Task 1 commit A.
- **Transport.** The completion remark is `macro completion kind=%0 label=%1 insert=%2 detail=%3 documentation=%4` (slice 2 appends ` snippet=%5`). Tests match its prefix `remark: macro completion kind=K label=L insert=I`. The remark belongs to group `MacroRole`, so every RUN that checks it passes `-Rmacro-role`.
- **Valid programs keep their meaning.** The NUL exists only in completion runs. No compile without `-code-completion-at` changes; the gate checks this.
- **Completion semantics** (exact; every task uses these):
  - A *completion string* is a string-literal token whose characters include the completion point:
    - any encoding prefix, raw or not, with or without a ud-suffix;
    - lexed in C++29, outside a preprocessor directive, not as a file name, and not in raw mode;
    - the cursor may be anywhere inside it, including a raw string's opening or closing delimiter.
  - The *offset* counts the characters of the spelling before the cursor, from the first character of the prefix, with the NUL removed. It is `std::size_t(-1)` when the spelling needs cleaning (a line splice or a trigraph).
  - The *identifier run* is the maximal run of `isAsciiIdentifierContinue` characters (`[A-Za-z0-9_]`) before the cursor, plus the same run after it. This matches the after-run of the lexer's identifier completion token (`LexIdentifierContinue`).
  - The filter is the run's part before the cursor.
  - The replaced range is the range `Preprocessor::Lex` sets for an identifier completion token made of the before part, the NUL and the after part: from the run's start to that token's `getEndLoc()`. So `zq^name` inside a string is replaced exactly like `zq^name` written as an identifier (Task 2 pins this).
  - Character constants, directive strings (`#pragma message`, `#error`, `#warning`, `#line`) and file names (`#include`, `#embed`, `__has_include`, header-unit `import`) keep today's lexer behaviour.
- **Columns in completion runs.** The NUL shifts the buffer after the cursor by one byte. On the cursor's line, every token after the cursor prints one column LATE (source column + 1). Lines below the cursor are unaffected. Slices follow the same rule (Task 2), so all positions in one run agree.
- **Examples.**
  - Examples are user code in the global namespace.
  - They use the fork API only through `#include <__meta/token_locations.h>` and `namespace mx = std::meta::__x;`.
  - While `macro_kit::completing(ts)` is true, a macro reports no `mx::__error`.
  - A macro that wants candidates never injects the completion string itself: the parser would give natural-language completion instead.
- **Builds and disk** (slice-1 lessons):
  - Build with `nice ninja -C build-llvm -j6 <targets>`; use `-j4` when `free -g` shows under 16 GB available.
  - `c-index-test`, `libclang`, `clangd` and `ClangdTests` link the lexer. Rebuild every one of them that a step runs.
  - Never start a build while a lit run uses the compiler.
  - Wait on long runs through their PID or a DONE marker file, with a Monitor armed.
  - Wipe `build-libcxx/libcxx/test/__config_cache__` before every libc++ lit run.
  - Prune `Output/` dirs after the gate. Check `df -h .` before a full build.
- **Commits.** One per task. Style: `[clang] ...`, `[clangd] ...`, `[examples] ...`, `[docs] ...`. No `Co-Authored-By` or Claude trailers (owner rule). Do not push until Task 7's gate is green.
- **GitHub.** Always `gh ... -R spwn02/clang-cxx26`. No private project names in issue text. Never close an issue without advisor validation.
- **Commands.** Shared ones are as in `slice-1-plan.md`'s Global Constraints: clang lit, libc++ with the cache wipe, ClangdTests, clangd lit, the examples build, Neovim. In addition:
  - An example task's lit run always covers the whole `clang/test/Reflection/macro-examples` directory.
  - completion: `build-llvm/bin/clang++ -std=c++29 -nostdinc++ -isystem libcxx/include -idirafter build-libcxx/include/c++/v1 -I cxx26/examples/macros/include -fsyntax-only -Xclang -code-completion-at=<file>:<line>:<col> <file> -o -`
  - contexts: `build-llvm/bin/c-index-test -code-completion-at=<file>:<line>:<col> <file> -std=c++29`
  - clangd probe: `build-llvm/bin/clangd --check=<file> --check-lines=<line> --check-completion`, with a `compile_flags.txt` beside the file.
  - replay: `bash cxx26/dev/clangd-replay/run-all.sh "$PWD/build-llvm/bin/clangd" > <out> 2>&1`. The evidence is two checks: `grep -c '^done ' <out>` equals the number of scenario directories (37 on 2026-12-14, plus those slices 2-4 add), and `grep FAIL <out>` prints nothing.
  - **fresh-process loop:** a bash script (zsh does not word-split). The tests must be in-tree paths that lit discovers. Write the loop like this:

    ```bash
    for i in $(seq 25); do
      n=$(build-llvm/bin/llvm-lit -v <tests> 2>&1 | grep -c '^PASS: ')
      [ "$n" = <number of tests> ] || echo "FAIL $i passed=$n"
    done
    ```

    A run that discovers no tests reports `passed=0`.
- **Tests state exact values:** remark and warning texts with `file:line:col`, `COMPLETION:` lines, `Completion contexts:` lines, LSP ranges, and replay items in `run.lua`'s format.
- **Negative checks must be able to fail.**
  - Every `CHECK-NOT` and `--implicit-check-not` sits on a RUN with a positive check.
  - Every `never-contain` replay line sits on a step with a matching `must-contain`.
  - Counts are checked with FileCheck on a `%t` file, never with `grep -c` in a pipe: lit runs pipelines with pipefail, and `grep -c` exits 1 on a zero count.
  - A test that pinned old behaviour is flipped, never deleted.
  - Refusal tests keep refusing. Example: `__complete` on a token that is not a completion token still returns false.
- **Red first.** Run every new test before the fix, and quote its red output in the commit body.

## Deviations from the design

- **Decided (ledger R10): mechanism (a), no per-invocation lexer mode.**
  - The meta-plan's mode, set before an invocation's opener, misses most invocations a user completes in:
    - completion runs skim every function body (`Parser::Parser` sets `SkipFunctionBodies`);
    - the statement lookahead, `ConsumeAndStoreUntil`/`ConsumeAndStoreFunctionPrologue` caching, and preprocessor argument collection all lex arguments before any opener.
  - Instead, in C++29 completion runs, the lexer lexes every completion string whole and flags it. The parser restores natural-language completion with five hooks and a net (the "K7 change list").
  - Task 1's gate still decides between building it (Task 2) and a documented limit (Task 2L).
- **Raw literals today.** #562's second comment says a raw literal "arrives cut at the cursor". In fact the token is lexed whole with the NUL inside it, and `stringize` (a `const char *`) stops at the NUL. Probe 2026-12-14:
  - `show!(R"(abc|def)", 7)` gives 3 tokens and size 6, against 11 without completion. The end column is +1.
  - A cursor between the `)` and the `"` of the closing delimiter gives `raw string missing terminating delimiter )"`.
- **Ruling: the raw-argument guard is specified here and built by the gaps plan** (#585 is its first user, and under (a) K7 needs no mode) - a guard with no user has no red test - cost if wrong: about 40 lines move into slice 5. The contract, canonical for the gaps plan:
  - header `clang/include/clang/Lex/Preprocessor.h`;
  - `class MacroRawArgumentLexingScope { Preprocessor &PP; public: explicit MacroRawArgumentLexingScope(Preprocessor &PP); ~MacroRawArgumentLexingScope(); };`, which increments and decrements a `Preprocessor` depth counter;
  - `bool Preprocessor::isLexingMacroRawArgument() const` returns `depth != 0`.

  It is armed immediately before `T.consumeOpen()`, because `consumeOpen` lexes the first argument token, at:
  - `ParseMacroInvocation`;
  - `ParseMemberMacroInvocation`;
  - `ParseDeclMacroInvocation`;
  - `ParseStmtMacroInvocation`;
  - `ParseMemInitMacroInvocation`;
  - `isStartOfStmtMacroInvocation`, around its `consumeOpen` and `skipToEnd`. That lookahead caches the arguments in the backtrack buffer, and the real parse replays them without re-lexing.

  It ends before the closer is consumed, so the token after `)` is lexed outside it. On the `ShapeError` path, `skipToEnd()` must be split into `SkipUntil(Close, StopBeforeMatch)` inside the guard and `consumeClose()` after it.

  These are not arming sites:
  - `SkipMacroTemplateArguments`, which lexes template arguments: C++, not raw;
  - `isStartOfQualifiedMacroInvocation` and `isStartOfDeclMacroInvocation`, which peek only up to the opener.

  These positions are lexed before or outside the guard (the R17 facts table that Task 1 measures):
  - inline member function bodies (`ConsumeAndStoreUntil`);
  - NSDMIs;
  - default arguments of member functions declared in their class (a non-member default argument is parsed directly, so it is covered by the guard);
  - in-class constructor mem-initializers (`ConsumeAndStoreFunctionPrologue` from `ParseCXXInlineMethodDef`);
  - delayed template parsing (`-fdelayed-template-parsing`);
  - completion-run skimmed bodies (`trySkippingFunctionBody`);
  - preprocessor macro arguments.
- **Ruling: `regex!` offers no completion in the pattern** - the spec promises none - a later slice adds group-name completion through the minted-token path.
- **Ruling: `__complete` is unchanged** - it records only at `tok::code_completion` tokens, minted ones included, and gives `false` on a completion string - one more call for a macro that wants candidates.
- **Ruling: minting keys on the flag** - `__slice` of a `HasCompletionPoint` token copies `HasCompletionPoint` onto the slice. Slice 4's Flags bullet already defers this to slice 5 ("Slice 5 changes this: it copies `HasCompletionPoint` onto slices of a completion string ... and it owns that propagation"); Task 1 Step 1 checks what landed. `__is_completion` stays false for slices, because it also requires a string-literal kind. Everywhere in this plan, "flagged string" means a string-literal kind with the flag, so a flagged slice (`tok::unknown`) never triggers a hook. `macro_id` mints only for a flagged slice that contains the cursor. A dependent invocation's stored argument has the flag cleared, so it never mints - cost if wrong: completion in dependent invocations, a spec non-goal.
- **Ruling: a minted token is a `tok::code_completion` at the identifier run's start, as a file location, with length 0 and no `IdentifierInfo`** - `CompletionDiagnostics` accepts remarks there, and `Preprocessor::Lex` would overwrite the lexer's filter and range from an `IdentifierInfo` - cost if wrong: clangd drops the candidates.
- **Ruling: slice positions agree with ordinary tokens in completion runs** - `__slice` on a flagged token places its location one byte later when `begin >= offset`, and adds the NUL's byte to its buffer length when `begin < offset < end`, while its text stays NUL-less (the exact rule is in Task 2's Produces). Slice 4's `SplitToken` then copies the right buffer bytes, and the printed column is one late, like every other token after the cursor - cost if wrong: located diagnostics on slices after the cursor are one column off in completion runs only.
- **Ruling: `format!` also offers its named arguments as candidates** (`variable`, detail `named argument`) - they are valid placeholder names - one loop to remove.
- **Ruling: no new record kind** - flagged tokens exist only in completion runs and are never serialized - so the two-expansion and preamble pins do not apply. Task 2 adds PCH and module RUNs.
- **#569's cause is two fork lookaheads**, not clangd and not local structs. Inside `n::id<decltype((cert_pa|))>`, a nested skip without a completion flag hands the token to `handleUnexpectedCodeCompletionToken`. That makes a class, namespace or recovery context come *first*, and clangd keeps the first callback. The two lookaheads:
  - `isTemplateIdBeforeScopeResolution` (CWG1771, every mode: `SkipUntil(Close, StopAtSemi)`);
  - in C++29, also `SkipMacroTemplateArguments` (from `isStartOfQualifiedMacroInvocation`).

  gdb (2026-12-14) shows the first as the first callback in C++26 and the second in C++29. clangd gives 0 results at the class site (`ClassStructUnion`) and the namespace site (`TopLevel`) in both modes.
- **Ruling: #569's fix applies in every mode** - the CWG1771 lookahead is fork code - pinned by Task 5's C++26 RUNs.
- **Ruling: #572 keeps `dd!(3 )|;` unchanged** - it matches `static_assert(true)|;` (187 lines, identical lists) - a follow-up issue. The fix does change the cursor-after-`;` cases on the declaration and statement paths, which Task 4 pins.
- **Ruling: the gate is G1-G5 with a hard cap of 150 changed lines in Lex/Parse** (the meta-plan said "near 100") - (a) needs five hooks, a net and a drain - cost: a larger diff than budgeted.
- **Ruling: `example-regex` gets no replay step** - an empty list gives a negative check nothing to pair with; `regex.cpp` pins the behaviour with a positive role check - cost: the editor path is checked by lit only.

## Review Focus

1. **A completion string in a function body and in an inline member body.** Completion runs skim both. The macro runs and sees the flag. Tests: Task 2 (`BODY`, `INLINE`, `STMT-NESTED`) and Task 6 (`CASE_COMPLETE_BODY`).
2. **A completion string outside any raw argument keeps natural-language completion.** This covers `static_assert`, `extern "C"`, attributes, `asm`, `= delete("")`, literal operators, `_Pragma`, stringize, `^^{ "x" }`, error recovery, and a macro that re-injects the string without leaving its stream behind. In C++26 everything is unchanged. Tests: Task 2 (`complete-natural-cxx29.cpp` in two modes, `AGAIN`).
3. **Edges:**
   - the opening and closing quotes;
   - a raw string's opening and closing delimiters;
   - `{|}`;
   - an unclosed `{na|`;
   - a line splice;
   - slices before, at and after the cursor.

   Tests: Task 2 and Task 6.
4. **An invocation inside a preprocessor macro argument** (`ID(format!("{cou|}"))`). Tests: Task 2 (`PPARG`) and Task 6.
5. **A dependent invocation** gets no completion, mints nothing, and stores no NUL. Tests: Task 2 (`DEPENDENT`, `DEPENDENT-INST`, `DEPENDENT-INST-MINT`).

---

## File structure

```
clang/lib/Lex/Lexer.cpp                          LexStringLiteral, LexRawStringLiteral
clang/include/clang/Lex/Preprocessor.h           CompletionStringLoc accessors
clang/lib/Lex/Pragma.cpp                         Handle_Pragma hook
clang/lib/Parse/ParseExpr.cpp                    ParseStringLiteralExpression hook
clang/lib/Parse/Parser.cpp                       SkipUntil hook; ParseExternalDeclaration / ParseTopLevelDecl net
clang/lib/Parse/ParseStmt.cpp                    trySkippingFunctionBody prologue check
clang/lib/Parse/ParseReflect.cpp                 ParseCXXReflectExpression hook; ParseMacroRawArgument; SkipMacroTemplateArguments (#569)
clang/lib/Parse/ParseTentative.cpp               isTemplateIdBeforeScopeResolution (#569)
clang/include/clang/Parse/Parser.h               InjectedTokenStreamScope (drain: Task 2; constructor: Task 4)
clang/include/clang/AST/MetaActions.h, clang/lib/Sema/SemaReflect.cpp   getCodeCompletionLoc
clang/lib/AST/ExprConstantMeta.cpp               is_completion, completion_offset, macro_slice, macro_id
libcxx/include/__meta/token_locations.h, metafunction_ids.h            __completion_offset
clang-tools-extra/clangd/CodeComplete.cpp        only if Task 3 Step 2 applies
clang/test/Reflection/expression-macro-string-completion.cpp, clang/test/Index/complete-natural-cxx29.cpp,
clang/test/PCH/macro-string-completion.cpp, clang/test/Modules/macro-string-completion.cppm   (Task 2)
clang/test/CodeCompletion/cxx29-after-macro-invocation.cpp (Task 4), cxx29-macro-lookahead-completion.cpp (Task 5)
libcxx/test/libcxx/meta/token_completion_offset.pass.cpp; clang-tools-extra/clangd/unittests/CodeCompleteTests.cpp
cxx26/examples/macros/include/{format,regex}.h; clang/test/Reflection/macro-examples/*.cpp; replay example-format
clang/docs/LanguageExtensions.rst, cxx26/examples/macros/README.md
```

New tests directly under `clang/test/Reflection/` copy the RUN flags of `expression-macro-token-roles.cpp` and add `-Rmacro-role`. Each case sits in its own `#if defined(CASE_<NAME>)` block, and each RUN passes its `-DCASE_<NAME>`.

## K7 change list

This section is part of the context of Tasks 1 and 2, like Global Constraints. Every item is gated by C++29 and completion.

1. **Lexer.** In `Lexer::LexStringLiteral` and `Lexer::LexRawStringLiteral`, when all of `LangOpts.CPlusPlus29`, `PP`, `!ParsingPreprocessorDirective`, `!ParsingFilename` and `!isLexingRawMode()` hold, the completion NUL:
   - calls `PP->setCompletionStringLoc(<literal start>)`;
   - sets `setCodeCompletionIdentifierInfo` and `setCodeCompletionTokenRange` from the identifier run (Global Constraints);
   - is not counted for the `null character(s) preserved` warning;
   - does not cut lexing.

   The raw lexer skips the NUL while it reads and matches the opening and closing delimiters. After `FormTokenWithChars`, set `Token::HasCompletionPoint`.
2. **`Parser::ParseStringLiteralExpression(bool, bool)`.** If any token of the concatenated run is flagged, call `cutOffParsing()` and `PP.CodeCompleteNaturalLanguage()`, then return `ExprError()`.
3. **`Parser::SkipUntil`.** Return `false` at a flagged string only when `StopAtCodeCompletion` is set and `ConsumeCodeCompletion` is not. This mirrors the `tok::code_completion` case: nested recursion passes both flags when the caller consumes.

   **`Parser::trySkippingFunctionBody`:** the prologue `any_of` also tests the flag.
4. **`Preprocessor::Handle_Pragma`.** A flagged string gets natural-language completion, and lexing is cut off, as the lexer branch does today.
5. **`Parser::ParseCXXReflectExpression`** (the `^^{ ... }` capture loop). A flagged string gets natural-language completion, followed by `cutOffParsing()` and `ExprError()`.
6. **Net.** It runs at the top of `Parser::ParseExternalDeclaration`, after the `isCodeCompletionReached` check, and on the `tok::eof` path of `Parser::ParseTopLevelDecl`. It fires when all of these hold:
   - `PP.getCompletionStringLoc()` is valid;
   - completion was not reached;
   - the string lies before `Tok` (`SourceManager::isBeforeInTranslationUnit`), or `Tok` is eof.

   It then calls `PP.CodeCompleteNaturalLanguage()` and `cutOffParsing()`.
7. **`InjectedTokenStreamScope`.**
   - The constructor also records the location of the first flagged token in `Toks`.
   - `finish()` drains the stream as it does for a completion token, when completion is reached, `Tok` is eof and `Tok`'s location equals that recorded location (`cutOffParsing` leaves `Tok` there).
8. **`Parser::ParseMacroRawArgument`.** A flagged string is stored as a copy of its spelling without the NUL. The NUL's position is `CCLoc` minus the spelling location. The length drops by one and the location is unchanged. The flag is kept, except with `ArgsUnparsed`, where it is cleared.
9. **Evaluator** (`clang/lib/AST/ExprConstantMeta.cpp`):
   - `is_completion` is true for `tok::code_completion`, and for a string-literal kind with `HasCompletionPoint`.
   - The new `completion_offset` (`MFRK_sizeT`, 1, 1) follows Task 2's Produces. It is computed from `Meta.getCodeCompletionLoc()` (new pure virtual in `MetaActions`, implemented in `MetaActionsImpl` as `Preprocessor::getCodeCompletionLoc()`) and the token's spelling location.
   - `macro_slice` maps positions and copies the flag (Rulings).
   - `macro_id` gets the minting branch before `makeLocatedIdentifier`.

---

### Task 1: Drift check, K7 investigation and decision

**Files:**
- Read only. Exceptions: the prototype patch `.superpowers/sdd/slice-5/k7-prototype.patch` (git-ignored), probe files under `$T`, and three temporary gate tests `clang/test/Reflection/k7-gate-{ns,body,pparg}.cpp`, which are never committed and are deleted after Step 5.

**Interfaces:**
- Consumes, from slice 4 (#561):
  - `__slice(token, begin, end)`: a `tok::unknown` token with `IsSlice`, slice data and location `Loc + begin`;
  - `__id(slice)`, evaluated by `macro_id`, which calls `makeLocatedIdentifier`;
  - `splitSliceIdentifiers`, which leaves `tok::code_completion` tokens alone;
  - `Token::IsSlice = 0x2000` and `Token::HasCompletionPoint = 0x4000`;
  - `tokenSourceIsSpelling`, true for `HasCompletionPoint` tokens;
  - the representation chosen by slice 4's Task 1 (candidate or fallback).
- Consumes, from slices 2-3: only the function names this plan cites, and the tail of `metafunction_ids.h`.
- Produces: a ruling comment on #562 with the decision, the matrix, and the R17 facts table. The table is also posted to #594.

- [ ] **Step 1: Drift check.**
  - Read the closing comments of #559, #560 and #561: `gh -R spwn02/clang-cxx26 issue view <n> --comments`.
  - `git grep` every function this plan cites.
  - Compare each Consumes item with what landed: names, signatures, flag values, the last `__metafn_` id, whether slice 4's injection copies buffer bytes at a slice's location (`SplitToken`), and where `macro_slice` sets the location.
  - Check that slice 4's `macro_slice` copies no flag but `IsSlice` (its Flags bullet leaves the `HasCompletionPoint` copy to this plan). If slice 4 landed a copy, record it: Task 2 then keeps it instead of adding one.
  - Record each difference as a ruling comment on #562. A missing consumed name stops the slice; report it.
- [ ] **Step 2: Probe matrix, today's values.**
  - The probe macro is `__macro show(std::meta::token_sequence ts = ^^{})`. It takes its first token `t` and reports `mx::__warning(t, std::format("n={} size={} completing={} endcol={}", ts.size(), std::string_view(std::meta::stringize(t)).size(), mx::__is_completion(t), mx::__token_end(t).column()))`, then returns `^^{ 0 }`.
  - `tshow` is the same as `template <class T> __macro tshow(...)`.
  - Canary: the same file without `-code-completion-at` gives the full size.

  | Row | Position | Today (2026-12-14) | Needed |
  |---|---|---|---|
  | R1 | `int a = show!(R"(abc|def)", 7);` at namespace scope | runs, n=3, size 6 (11 without completion), endcol +1 | flag, size 11 |
  | R2 | `int a = show!("abc|def", 7);` | does not run; contexts `Natural language` | as R1 |
  | R3 | R1 inside a function body | does not run (skimmed) | as R1 |
  | R4 | inline member function body | does not run | as R1 |
  | R5 | lambda body at namespace scope | runs | as R1 |
  | R6 / R7 | NSDMI / default argument | runs | as R1 |
  | R8 | statement `show!(R"(ab|c)");` in a lambda | runs | as R1 |
  | R9 | `tshow!<int>(R"(ab|c)")` | measure | as R1 |
  | R10 | `#define ID(x) x` / `int z = ID(show!("ab|c"));` | measure | as R1 |
  | R11 | `template <class T> int g() { return tshow!<T>(R"(ab|c)"); }` | 0 lines | no run, no error, `Natural language` |
  | R11b | `auto lam = []<class T>(T) { return tshow!<T>(R"(ab|cdef)"); }(0);` | runs at instantiation, size 5 | runs once, completing=false, size 11 |
  | R12 | `int x(show!(R"(ab|c)"));` (tentative) | measure | as R1, runs once |
  | R13 | `show!(R"(ab)|")` / `show!(R"de|l(x)del")` | delimiter error / measure | as R1, no error |
  | R14 | the string RUNs of `regex.cpp` (today 92:48, 96:46) and `format.cpp` (today 84:31) | empty output | see Task 6 |
  | R15 | outside raw arguments: namespace string, char, body string, `static_assert`, `extern "C"`, `asm("x|")`, `= delete("x|")`, `operator "|"_x`, unknown attribute `[[zq::u("x|")]]`, `^^{ "x|" }` in a consteval function, `#pragma message`, `_Pragma`, a string skipped by error recovery in a class body, raw string at namespace scope, raw opening delimiter | `Natural language`, except the raw strings: `Unknown` plus every context | `Natural language` for every row |
  | R16 | `#include "a|"`, `#embed "a|"`, `#if __has_include("a|")`, `import "a|";` | measure | unchanged |
  | R17 | which positions lex the argument before `consumeOpen` | code reading: R3, R4, R6, R7, R8, R10, in-class mem-initializers, delayed templates | facts table |

  For R17:
  - Break on `Lexer::LexStringLiteral` with `gdb -batch`, and record the caller: `isStartOfStmtMacroInvocation`, `ConsumeAndStoreUntil`, `ConsumeAndStoreFunctionPrologue`, `trySkippingFunctionBody`, preprocessor argument collection, or `ParseMacroRawArgument`.
  - Add a row for a constructor mem-initializer written in the class, as in `clang/test/Reflection/mem-init-macros.cpp`.
- [ ] **Step 3: Prototype.**
  - Implement items 1-8 of the "K7 change list", plus the `is_completion` part of item 9, with no tests yet.
  - Rebuild: `nice ninja -C build-llvm -j6 clang c-index-test libclang clangd ClangdTests`.
  - Copy `show!` and rows R1, R3 and R10 into the three temporary gate tests. Each file holds one RUN with exact checks (`completing=true size=11` and so on).
  - Fill in the "after" values of the matrix.
  - Save `git diff -- clang` as the patch.
- [ ] **Step 4: Gate.** Build (Task 2) only if every criterion below holds on the prototype:
  - **G1:** rows R1-R13, R15 and R16 give the "Needed" column.
  - **G2:** these give unchanged results:
    - `clang/test/Index`, `clang/test/CodeCompletion`, `clang/test/Lexer`, `clang/test/Preprocessor` and `clang/test/Reflection`;
    - C++29 runs of the pins (temporary, not committed): `clang/test/CodeCompletion/included-files.cpp` with one RUN copied and given `-std=c++29`, and the clangd pins `CompletionTokenRange`, `IncludedCompletionKinds`, `NoCrashAtNonAlphaIncludeHeader`, `CompleteIncludeIfCodePatternsNone` and `AllowImplicitCompletion` with `TU.ExtraArgs = {"-std=c++29"}`;
    - ClangdTests `CompletionTest.*`.
  - **G3:** the fresh-process loop on the three `k7-gate-*.cpp` files shows `passed=3` in all 25 iterations.
  - **G4:** at most 150 changed lines in `clang/lib/Lex`, `clang/lib/Parse`, `clang/include/clang/Lex` and `clang/include/clang/Parse` together (`git diff --numstat`).
  - **G5:** R15 under `-std=c++26` is identical to today.

  If a criterion fails and its fix does not fit G4, take the limit branch (Task 2L).
- [ ] **Step 5: Record and reset.**
  - Post a comment on #562 that starts `Ruling: K7 <implemented|documented limit> - <G1-G5 results> - <cost if wrong>`, with the matrix and the R17 table. Post the R17 table on #594 too.
  - Delete the three gate tests and the temporary pin edits.
  - Run `git checkout -- clang clang-tools-extra` (the pin twins live in `clang-tools-extra`). Do not use `git stash`.
  - Rebuild the same targets, then re-run R2 as a canary: the macro must not run. Without this rebuild, Task 2's red step would run the prototype binary.
  - No commit.

### Task 2: K7 in the compiler (implement branch)

**Files:**
- Modify: every file of the "K7 change list". Also `libcxx/include/__meta/token_locations.h` and `metafunction_ids.h`.
- Test: `clang/test/Reflection/expression-macro-string-completion.cpp`, `clang/test/Index/complete-natural-cxx29.cpp`, `clang/test/PCH/macro-string-completion.cpp`, `clang/test/Modules/macro-string-completion.cppm`, `libcxx/test/libcxx/meta/token_completion_offset.pass.cpp`, and ClangdTests `CompletionTest.MacroString*`. Also: a `-std=c++29` RUN added to `clang/test/CodeCompletion/included-files.cpp`, and C++29 twins (`...Cxx29`, `ExtraArgs = {"-std=c++29"}`) of the five clangd pins.

**Interfaces:**
- Consumes: Task 1's ruling; slice 4's `macro_slice`, `macro_id` and `makeLocatedIdentifier`.
- Produces:
  - `SourceLocation Preprocessor::getCompletionStringLoc() const` (invalid when no completion string was lexed) and `void Preprocessor::setCompletionStringLoc(SourceLocation)`.
  - `virtual SourceLocation MetaActions::getCodeCompletionLoc() const = 0`.
  - `consteval std::size_t std::meta::__x::__completion_offset(token)` returns:
    - for a completion string, its offset;
    - for a `tok::code_completion` token, the length of its prefix before the cursor;
    - otherwise `std::size_t(-1)`.
  - `__is_completion` is true for completion tokens and completion strings, and false for slices.
  - `__slice(t, b, e)` on a flagged `t` (a completion string, or a flagged slice) at file location `L`, with `CC = Meta.getCodeCompletionLoc()` (the NUL's file location):
    - copies `HasCompletionPoint`, so a slice of a flagged slice is flagged too;
    - gets location `L + b + 1` when `L < CC` and `L + b >= CC`, and `L + b` otherwise. For a completion string this is `+1` exactly when `b >= off`. For an outer slice that starts after the cursor, nothing is added, because its buffer bytes and text agree;
    - gets buffer length `e - b`, plus 1 when its location is before `CC` and `L + e > CC` (it spans the NUL). The empty slice at the cursor (`b == e == off`) gets location `CC + 1` and length 0;
    - keeps its text NUL-less.
  - `__id(s)`, in `macro_id` before `makeLocatedIdentifier`: when `s` is flagged and contains the cursor, it returns a `tok::code_completion` token. The token is at the file location of the identifier run's start, with length 0, no `IdentifierInfo`, no `IsSlice` and no `HasCompletionPoint`. `s` with location `S` and length `N` contains the cursor when `S < CC && S + N >= CC`, or `S == CC + 1`. This is `b <= off <= e` in the original string's offsets, the empty slice at the cursor included. Every other slice goes to `makeLocatedIdentifier` as slice 4 defines, and the result carries no `HasCompletionPoint`.

- [ ] **Step 1: Write the failing tests.**

  `expression-macro-string-completion.cpp` declares `int zqname = 1; int zqother = 2;` and these macros:
  - `probe!`: for each string-literal token `t` of its argument, reports `mx::__warning(t, std::format("completing={} offset={} spelling={}", int(mx::__is_completion(t)), <offset, or "npos">, std::meta::stringize(t)))`. Returns `^^{ 0 }`.
  - `tprobe!`: the same as a macro template.
  - `zqcc!` (and `tzqcc!`, its template twin):
    - mints `m = mx::__id(mx::__slice(t, 1, size - 1))` from its first string;
    - calls `mx::__complete(m, "zqarg", "zqarg", mx::__completion_kind::variable)`;
    - reports `mx::__warning(t, "complete-on-string=" + std::to_string(int(mx::__complete(t, "x", "x"))))`;
    - returns `^^{ ( \(m) ) }`.
  - `again!`: takes the first token `t` of its argument and returns `^^{ \(t) }`.
  - `slicepos!("ab|cd", x)`:
    - reports `mx::__warning(mx::__slice(t, 1, 2), "before")` and `mx::__warning(mx::__slice(t, 3, 4), "at")` (slice 4's located diagnostic on a slice);
    - reports `mx::__warning(<the token x>, "after")`;
    - returns `^^{ 0 }`.

  Every RUN has `-DCASE_<NAME>`, `-Rmacro-role`, `-code-completion-at` on its case and `--implicit-check-not=error:`. Expected warnings:
  - `NS` `probe!("ab|cd")` gives `completing=1 offset=3 spelling="abcd"`.
  - `RAW` `R"(ab|cd)"` gives `offset=5 spelling=R"(abcd)"`.
  - `DELIM` `R"(ab)|"` gives `offset=6 spelling=R"(ab)"`.
  - `ODELIM` `R"de|l(x)del"` gives `offset=4 spelling=R"del(x)del"`.
  - Edge cases:
    - `OPEN` `"|ab"` gives `offset=1`;
    - `CLOSE` `"ab|"` gives `offset=3`;
    - `PREFIX` `u8"|x"` gives `offset=3 spelling=u8"x"`;
    - `ESCAPE` `"a\n|b"` gives `offset=4`;
    - `SPLICE` gives `offset=npos`.
  - `AFTER` `probe!("ab"|)` gives `completing=0 offset=npos spelling="ab"`.
  - `TWO` `probe!("ab", "c|d")` gives `completing=0 offset=npos spelling="ab"`, then `completing=1 offset=2 spelling="cd"`.
  - These positions each give `completing=1 offset=3 spelling="abcd"`, exactly once (`--implicit-check-not=completing=`):
    - `BODY`;
    - `INLINE`;
    - `LAMBDA`;
    - `NSDMI`;
    - `DEFARG`;
    - `STMT` (`probe!("ab|cd");` in a body);
    - `STMT-NESTED` (`probe!(("ab|cd"));` in a body);
    - `TEMPLATE` (`tprobe!<int>`);
    - `PPARG` (`ID(probe!("ab|cd"))`, warning at the spelled string);
    - `TENTATIVE` (`int x(probe!("ab|cd"));`).
  - `DEPENDENT`: `#warning anchor`, then `template <class T> int g() { return tprobe!<T>("ab|cd"); }`. The RUN checks `warning: anchor` with `--implicit-check-not=completing=`.
  - `DEPENDENT-INST`: `auto lam = []<class T>(T) { return tprobe!<T>("ab|cd"); }(0);`. It gives exactly `completing=0 offset=npos spelling="abcd"`. Instantiation happens before the net (probe R11b).
  - `DEPENDENT-INST-MINT`: the same with `tzqcc!<T>("zqname|")`. It gives `warning: complete-on-string=0`, with `--implicit-check-not='remark: macro completion'` and `--implicit-check-not=COMPLETION:`.
  - `MINT` `zqcc!("zqn|")` gives:
    - `remark: macro completion kind=5 label=zqarg insert=zqarg`;
    - `warning: complete-on-string=0`;
    - `COMPLETION: zqname : [#int#]zqname`, with `--implicit-check-not=zqother`.
  - `MIDDLE` `"zq|name"` gives both names. `EMPTY` `"|"` gives both names.
  - `AGAIN` `#warning anchor` then `again!("ab|")`: `warning: anchor`, no `COMPLETION:`, no `error:`.
  - `SLICEPOS`: with completion, `before` at the source column of `a`, and `at` and `after` each at their source column + 1. Without completion (same case), all three are at their source columns.
  - `CANARY`: one RUN per `probe!` case without `-code-completion-at`. Each gives `completing=0 offset=npos` and the full spelling.
  - In-test fresh-process loops (`%python`, 30 processes, as in `clang/test/CodeCompletion/cxx29-token-macro-raw-arg.cpp`) on `NS`, `BODY` and `PPARG`.

  `complete-natural-cxx29.cpp` follows the style of `clang/test/Index/complete-natural.m`. For each R15 row, plus a string in a preprocessor argument, `#define S(x) #x` with `S("a|")`, an expression-parameter macro argument and `again!("ab|")`, it checks `Completion contexts:`, then `CHECK-NEXT: Natural language`, then `CHECK-NEXT: DONE`. The C++26 RUNs drop the macro, `^^{}` and C++29-only rows, and expect today's lines. The raw-string rows' C++26 lines are copied from today's output.

  PCH and module: `probe!` comes from a PCH or a module interface (as `clang/test/PCH/macro-token-locations.cpp` and `clang/test/Modules/macro-token-locations.cppm` do). `NS` gives the same warning.

  `token_completion_offset.pass.cpp`, with the `UNSUPPORTED` line of `token_roles.pass.cpp`: `static_assert` that `__completion_offset(t) == std::size_t(-1)` and that `!__is_completion(t)` hold for a string.

  ClangdTests next to `MacroSuppliedRawArgument`, with `useRealLibcxx` and `zqcc!` inlined:
  - `MacroStringMintedToken` `zqcc!("zqn^")`: contains `zqname` and `zqarg`, not `zqother`.
  - `MacroStringRangeLikeIdentifier`: the `CompletionTokenRange` of `zqname` for `"zq^name"` equals the range for `int y = zq^name;` in the same TU; likewise `"zqn^"` against `zqn^`.
  - `MacroStringEmptyPrefix` `"^"`: both names, with an empty range at the cursor.
  - `MacroStringIgnored`: a macro that ignores the offset gives no items. The positive check is `int y = zqo^;` in the same TU, which gives `zqother`.
- [ ] **Step 2: Run them red.**
  - First `nice ninja -C build-llvm -j6 ClangdTests`.
  - Expected red: `NS`, `BODY` and `PPARG` give no warning; `RAW` gives the truncated spelling; `DELIM` gives the error; the raw rows give every context; `__completion_offset` does not compile; `MacroString*` has no items.
  - The C++29 pin twins pass already: they are pins, not red tests.
- [ ] **Step 3: Implement** the "K7 change list". `git apply` the Task 1 patch for items 1-8, then add item 9 and the header (the declaration and its offset comment). Replace the comment "Completion is unavailable inside string literals and comments because lexing stops before the raw argument closes" with the completion-string rule. Comments stay unavailable.
- [ ] **Step 4: Rebuild and run.**
  - `nice ninja -C build-llvm -j6 clang c-index-test libclang clangd ClangdTests`.
  - lit on `clang/test/Index`, `clang/test/CodeCompletion`, `clang/test/Lexer`, `clang/test/Preprocessor`, `clang/test/Reflection`, `clang/test/PCH` and `clang/test/Modules`.
  - libc++ `libcxx/test/libcxx/meta`.
  - The fresh-process loop on the new Reflection test.
  - ClangdTests `CompletionTest.*`.

  All PASS. If a `MacroString*` failure comes from clangd and not the compiler, mark that test `DISABLED_`, name Task 3 in the commit body, and fix it there.
- [ ] **Step 5: Commit** `[clang] Completion inside a string literal of an expression macro's raw argument (K7)`.

### Task 2L: K7 as a documented limit (limit branch only)

**Files:**
- Modify: `clang/docs/LanguageExtensions.rst`, the comment in `libcxx/include/__meta/token_locations.h`, `cxx26/examples/macros/README.md`.
- Test: `clang/test/Reflection/expression-macro-string-completion.cpp` (new), `macro-examples/format.cpp`, `regex.cpp`.

- [ ] **Step 1: Pin today's behaviour.** The test defines `__macro show(std::meta::token_sequence ts = ^^{})`, which reports `mx::__warning(t, std::format("size={} completing={}", std::string_view(std::meta::stringize(t)).size(), mx::__is_completion(t)))` for its first token `t` and returns `^^{ 0 }`. It has three cases, each with `#warning anchor` first:
  - `PLAIN` `int a = show!("abc|def", 7);`, cursor after `abc`: `warning: anchor`, with `--implicit-check-not=size=`;
  - `RAW` `int a = show!(R"(abc|def)", 7);`: `size=6 completing=false`; the no-completion RUN gives `size=11`;
  - `DELIM` `show!(R"(ab)|")`: `error: raw string missing terminating delimiter )"`.

  Give the `format.cpp` and `regex.cpp` string RUNs a `#warning anchor` before the case and a positive check on it, since today they pass on empty output.
- [ ] **Step 2: Docs and commit.** The header comment and `LanguageExtensions.rst` state:
  - a plain literal: the macro does not run;
  - a raw literal: delivered whole, spelling cut at the cursor;
  - the closing-delimiter error;
  - the reason, taken from Task 1's ruling.

  The README marks K7 as a limit. Commit `[docs] Completion inside a string literal of a raw argument is a documented limit (K7)`. In this branch:
  - Task 3 keeps only Step 1;
  - Task 6 keeps `regex.h`'s `cut` heuristic and rewords only its comment, to say why the literal arrives cut (the reason from Task 1's ruling); the `regex.cpp` RUNs were already fixed in Step 1;
  - Task 7 follows its limit lines.

### Task 3: clangd - pins, and the `CompletionDiagnostics` change if needed

**Files:**
- Test: `clang-tools-extra/clangd/unittests/CodeCompleteTests.cpp`.
- Modify, only if Task 2 disabled a test: `clang-tools-extra/clangd/CodeComplete.cpp` (`CompletionDiagnostics::HandleDiagnostic`, `CodeCompleteFlow::runWithSema`).

**Interfaces:**
- Consumes: Task 2's tests.
- Produces: nothing new, unless Step 2 applies.

- [ ] **Step 1: Pin.** `CompletionTest.PlainStringNoItems`: `const char *s = "zq^";` gives no items in C++29 and C++26. The positive check is `int y = zq^;` in the same TU, which gives both names. This is today's behaviour, so the test passes at once.
- [ ] **Step 2 (only if Task 2 disabled a test):** re-enable it and see it red. Then:
  - `HandleDiagnostic` accepts a `remark_macro_completion` at the main-file location `cursor - HeuristicPrefix.Name.size()` when the cursor is inside a string literal;
  - `runWithSema` uses the preprocessor's completion token range when it is valid.
- [ ] **Step 3: Pins.** ClangdTests `CompletionTest.*` and clangd lit: all PASS. The five pins and their C++29 twins pass unchanged. `allowImplicitCompletion` needs no change: letters are invoked requests, and the `.` in `{p.}` is already a trigger.
- [ ] **Step 4: Commit** `[clangd] Pin: no items in a plain string (K7)`, or `[clangd] Accept macro candidates at a prefix inside a string (K7)` if Step 2 ran.

### Task 4: #572 - completion right after an invocation

**Files:**
- Modify: `clang/include/clang/Parse/Parser.h` (the `InjectedTokenStreamScope` constructor).
- Test: `clang/test/CodeCompletion/cxx29-after-macro-invocation.cpp` (new); ClangdTests `CompletionTest.AfterExpressionMacroInvocation`.

**Interfaces:**
- Consumes: nothing.
- Produces: the constructor consumes with `P.ConsumeAnyToken(/*ConsumeCodeCompletionTok=*/true)`. A completion token after the invocation stays in `SavedTok`, and the parser meets it after the expansion. This happens at every construction site, including the declaration and statement paths after their `;`.

- [ ] **Step 1: Write the failing tests.** The file declares:
  - `int f(int); int zqname;`;
  - `__macro d(std::meta::token_sequence ts = ^^{})`, which warns `mx::__warning(*ts.begin(), "d ran")` and returns `^^{ 0 }`;
  - `__macro dd(...)`, which returns `^^{ struct zq_type_from_macro {}; }` (a declaration macro), plus `struct zq_type_plain {};`;
  - `__macro sd(...)`, which returns `^^{ int zq_from_stmt = 0; }` (a statement macro), with `int zq_before = 0;` before it in the body.

  Each RUN writes `%t.<case>`, which FileCheck reads.
  - `int b = d!(3 )|;`, `d!(3 )|;` in a body and `int c = d!(3 ) |;` each give a non-zero count today (writer's probe: 189, 1170 and 1171). The expected result is `warning: d ran` with `--implicit-check-not=COMPLETION:`. The baselines `int a = f(3 )|;`, `f(3 )|;` and `int c2 = f(3 ) |;`, each preceded by `#warning anchor`, give 0 today and are checked the same way. If the fixed count is not 0, the rule is equality with the baseline from the same file.
  - Next line after the declaration path: `dd!(3 );` then `zq|` on the next line. The expected result is `COMPLETION: zq_type_from_macro` exactly once (a positive check plus `CHECK-NOT`) and `COMPLETION: zq_type_plain`. It is red today: the expansion's name is missing.
  - Next line after the statement path: `sd!(3 );` then `zq|` gives `COMPLETION: zq_from_stmt` once and `zq_before` once. It is red today (`zq_before` twice, no `zq_from_stmt`).
  - Declaration-path pin: `dd!(3 )|;` keeps completing. Check one namespace-context line from today's output, which equals `static_assert(true)|;`'s list.

  ClangdTests: `int b = d!(3 )^;` gives the same label set as `int b = f(3 )^;`. The positive anchor is `int e = d!(3 ) + zqn^;`, which contains `zqname`.
- [ ] **Step 2: Run them red.**
- [ ] **Step 3: Implement.** Re-run `clang/test/CodeCompletion/cxx29-*.cpp` to check `finish()`'s drains, including Task 2's flagged-string drain.
- [ ] **Step 4: Run** lit `clang/test/CodeCompletion clang/test/Reflection`, ClangdTests `CompletionTest.*`, and the fresh-process loop on the new test. All PASS.
- [ ] **Step 5: Commit** `[clang] A completion token after a macro invocation is not taken by the injected stream (#572)`.

### Task 5: #569 - two lookaheads complete in the wrong context

**Files:**
- Modify: `clang/lib/Parse/ParseTentative.cpp` (`Parser::isTemplateIdBeforeScopeResolution`, the bracket case); `clang/lib/Parse/ParseReflect.cpp` (`Parser::SkipMacroTemplateArguments`).
- Test: `clang/test/CodeCompletion/cxx29-macro-lookahead-completion.cpp` (new); ClangdTests `CompletionTest.QualifiedTemplateArgumentKeepsContext`.

**Interfaces:**
- Consumes: nothing.
- Produces:
  - `isTemplateIdBeforeScopeResolution` uses `SkipUntil(Close, StopAtSemi | StopAtCodeCompletion)`, and returns `false` when that returns false. This matches its top-level completion case.
  - `SkipMacroTemplateArguments` uses `T.skipToEnd(/*ConsumeCodeCompletion=*/true)` and `ConsumeAnyToken(/*ConsumeCodeCompletionTok=*/true)`.

- [ ] **Step 1: Write the failing tests.** The source has no macros: `namespace n { template <class T> using id = T; } int cert_path = 1;`. The cursor goes inside `decltype(())` at three sites:
  - class: `struct S { n::id<decltype(())> m; };`
  - namespace: `n::id<decltype(())> top = 0;`
  - statement: `void f() { n::id<decltype(())> local = 0; }`

  Each site gets a C++29 RUN and a C++26 RUN. Each writes `%t.<site>.<std>`, read by FileCheck with:
  - the positive check `CHECK: COMPLETION: cert_path : [#int#]cert_path`, followed by `CHECK-NOT: COMPLETION: cert_path`;
  - the site's wrong-context marker as `--implicit-check-not`: class `COMPLETION: virtual`, namespace `COMPLETION: Pattern : namespace`, statement `Pattern : return`.

  Measured 2026-12-14 (C++29 / C++26): each marker appears 2 / 1 times, and `cert_path` appears 1 / 1 times at the class and namespace sites and 3 / 2 times at the statement site. Without a template-id, the same sites show 0 markers and `cert_path` once.

  ClangdTests in both modes: `n::id<decltype((cert_pa^))>` at the three sites, plus the issue's local struct written with `std::decay_t`, each `Contains(named("cert_path"))`. Today the class site (`ClassStructUnion`, 0) and the namespace site (`TopLevel`, 0) fail in both modes. The statement site passes; keep it as a pin.
- [ ] **Step 2: Run them red.**
- [ ] **Step 3: Implement** both changes.
- [ ] **Step 4: Run** lit `clang/test/CodeCompletion clang/test/Reflection clang/test/CXX/drs` (CWG1771) and ClangdTests `CompletionTest.*`. All PASS.
- [ ] **Step 5: Commit** `[clang] Template-id and macro lookaheads stop at a completion token (#569)`. The body states the corrected diagnosis.

### Task 6: Examples - `format!` completes in a placeholder; strings stay quiet

**Files:**
- Modify: `cxx26/examples/macros/include/format.h` (the parser class where `completing_` is set and the format string is read; `expand()`'s completing branch). Also `regex.h`, where `compile()`'s `cut` heuristic and its comment "The editor completing inside a string literal cuts the literal short at the cursor" are removed (implement branch; under Task 2L the heuristic stays and only the comment changes).
- Test: `clang/test/Reflection/macro-examples/{format,regex,html,json,sql,grammar,args,tr}.cpp`; `cxx26/dev/clangd-replay/scenarios/example-format/{t.cpp,steps.json,expect}`.

**Interfaces:**
- Consumes: Task 2 (`__completion_offset`, minting); slice 4 (`__slice`, `__id`).
- Produces: `format!`/`println!` behaviour when the format string is a completion string:
  - Map the offset into the literal's content.
  - Find the placeholder whose name region contains the offset, end included. The region starts after `{` and ends at `}`, at `:` or at the end of the content. `{{` is skipped.
  - If the region is empty or a member path `a.b.c`: mint the segment that holds the cursor with `__id(__slice(...))`. Take the earlier segments the same way, and drop the later ones. The expansion is `( seg0 . seg1 . <minted> )`.
  - For a path of one segment, also call `__complete(minted, name, name, variable, "named argument")` for each named argument.
  - Otherwise (a positional index, a spec or literal text): today's completing expansion, with no candidates and no error.
  - The flagged token itself is never injected.

- [ ] **Step 1: Write the failing tests.**

  `format.cpp`: every RUN has `--implicit-check-not=error:`. `--implicit-check-not='COMPLETION:'` is added only where the prefix admits one name (STRING, UNCLOSED, BODY, PPARG, PRINTLN; confirm against the output) or none (SPEC, TEXT).
  - `CASE_COMPLETE_STRING` (today 84:31, `{cou|}`) flips to `COMPLETION: count : [#int#]count` and `remark: macro completion kind=5 label=n insert=n`. Its "(the compiler does not complete in a string literal ...: K7)" comment is rewritten.
  - New cases:
    - `EMPTY` `format!("{|}", count)`: `COMPLETION: count : [#int#]count`.
    - `MEMBER` `struct point { int x; int y; }; point p;` with `format!("{p.|}")`: `COMPLETION: x : [#int#]x` and `COMPLETION: y : [#int#]y`.
    - `UNCLOSED` `format!("{cou|")`: `COMPLETION: count`.
    - `BODY` `int local = 1;` with `format!("{loc|}")` in a function: `COMPLETION: local : [#int#]local`.
    - `PPARG` `ID(format!("{cou|}"))`: `COMPLETION: count`.
    - `PRINTLN` `println!("{cou|}")`: `COMPLETION: count`.
    - `SPEC` `format!("{count:>1|0} {n}", n = 1)` and `TEXT` `format!("ab|c {n}", n = 1)`: no `COMPLETION:`. The positive check is `format!`'s role remark on the named argument `n` (`kind=2 modifiers=1`). It is printed at the completion run's column, which is `n`'s source column + 1, because `n` follows the cursor on its line.

  `regex.cpp` `STRING` (today 92:48) and `PLAIN` (today 96:46):
  - expect `<file>:<line>:25: remark: macro role kind=26 modifiers=0 expansion=1` and column 24 respectively (both before the cursor; confirm against the output);
  - with `--implicit-check-not=COMPLETION:`, `--implicit-check-not=error:` and `--implicit-check-not='remark: macro completion'`;
  - the comment becomes: "no completion by design (spec); the macro runs quietly".

  One RUN each in `html.cpp` (text or attribute value), `json.cpp` (key), `sql.cpp` (string literal, if its grammar has one), `grammar.cpp` (terminal), `args.cpp` (help string) and `tr.cpp` (message):
  - the cursor in the string gives no `error:` and no `COMPLETION:`;
  - the positive check is the role remark the macro sets on its first token (location and kind taken from the output and checked against the header);
  - `tex!`, `qty!` and `bitflags!` take no strings; confirm in their headers.

  Replay `example-format` (`t.cpp` has 11 lines today):
  - Append `auto in_string = format!("{count} {n}", n = count);` as the next line. Add a step on it at col 30 (0-based, after `cou`) labelled `completion-in-string`, expecting:
    - `completion-in-string must count edits= insertText=count kind=6 detail= documentation=`
    - `must-contain insertText=count`
    - `never-contain format_lib`
  - Append `auto in_named_str = format!("{n}", n = count);` with a step after `{n` labelled `completion-named-arg`, expecting:
    - `completion-named-arg must n edits= insertText=n kind=6 detail=named argument documentation=`. The shape comes from `example-grammar`'s `completion-in-rule must term edits= insertText=term kind=7 detail=rule documentation=`; take `kind` from the output.
    - `must-contain detail=named argument`
- [ ] **Step 2: Run them red.** A per-example RUN that shows an `error:` is a real gap: fix that example's completing path in this task and note it in the report.
- [ ] **Step 3: Implement** `format.h` and the `regex.h` cleanup.
- [ ] **Step 4: Run**
  - `build-llvm/bin/llvm-lit -sv clang/test/Reflection/macro-examples`;
  - libc++ `libcxx/test/std/experimental/token-injection`;
  - the full replay (`done` count equal to the scenarios, no `FAIL`);
  - the fresh-process loop on `format.cpp`.

  All PASS.
- [ ] **Step 5: Commit** `[examples] format! completes names inside a placeholder; examples stay quiet in their strings (K7)`.

### Task 7: Docs, gate, editor check, cost, close

**Files:**
- Modify: `clang/docs/LanguageExtensions.rst`, the comments in `token_locations.h` (if needed), `cxx26/examples/macros/README.md`.

- [ ] **Step 1: Docs.**
  - `LanguageExtensions.rst` (implement branch):
    - completion strings, their filter and range;
    - `__completion_offset`;
    - `__is_completion` on completion strings;
    - minting by `__id`;
    - `__complete` unchanged;
    - natural-language completion outside raw arguments;
    - char constants and directives unchanged.
  - README:
    - drop "completion inside the string (K5-K7)" from `format!`'s row;
    - `regex!`: no completion "by design";
    - remove the K7 limit line;
    - update the K-to-issue sentence.
  - Limit branch: Task 2L's text.
- [ ] **Step 2: Gate** on the last commit, stopping at the first failure:
  1. `nice ninja -C build-llvm -j6`
  2. `nice ninja -C build-llvm -j6 clang-test-depends ClangUnitTests ClangdTests c-index-test libclang`
  3. `cxx26/dev/testrun.sh check-clang`, in the background with a DONE marker
  4. ClangdTests (all)
  5. clangd lit
  6. libc++ `libcxx/test/std/experimental/token-injection libcxx/test/libcxx/meta`, cache wiped
  7. the full replay
  8. `ninja -C build-examples -t clean`, then the examples build and ctest
- [ ] **Step 3: Vocabulary audit.**
  - Make an include dir from `libcxx/include` plus `__config_site` and `__assertion_handler` from `build-libcxx/include/c++/v1`.
  - Clone the draft at tag `n5050` (`--depth 1`).
  - Run `python3 -I libcxx/utils/vocabulary_audit.py --draft <draft> --sd6 libcxx/utils/sd6_lib_macros.txt --allow libcxx/utils/vocabulary_allowlist.txt --clang build-llvm/bin/clang++ --include <dir>`. It must report `0 unexplained entries`; otherwise add an allow-list line citing #562.
- [ ] **Step 4: Editor check.**
  - Implement branch:
    - Step 2.7's `completion-in-string` and `completion-named-arg` results are the evidence. The replay runs in Neovim with blink.
    - `cxx26/dev/nvim-check/run.sh .../example-format/t.cpp <out>` shows no `DIAG` on the appended lines, and the earlier `TOKEN` lines are unchanged from before Task 6 (diff the two outputs).
    - In Neovim by hand: typing `{cou` inside a new `format!` string offers `count`. Write a one-line note.
  - Limit branch: the nvim-check run only.
- [ ] **Step 5: Cost.**
  - `cxx26/dev/macro-examples/measure-clangd.sh build-llvm/bin/clangd format <count>`, then the same for `regex`. Compare with #558's closing table.
  - Implement branch only: completion latency, as the median of 3 `time build-llvm/bin/clangd --check=<example-format t.cpp> --check-lines=<in_string line> --check-completion` runs, against `--check-lines=<in_arg line>`.
  - A delta over 1 s gets a performance issue before the close.
- [ ] **Step 6: Prune** `Output/` under `build-llvm/tools/clang/test` and `build-libcxx/libcxx/test`.
- [ ] **Step 7: Close.**
  - Get the advisor's validation.
  - Push `cxx29`, and check with `git ls-remote` that the remote matches HEAD.
  - Then, chained with `&&`:
    - tick #562's checklist;
    - comment on #562: the Task 1 ruling and matrix, the gate table, the replay evidence, the editor note, the cost table, and the raw-literal correction;
    - close #562;
    - comment on and close #572: the counts before and after; the declaration path `|;` unchanged; the next-line cases fixed;
    - comment on and close #569: the two lookaheads, the three sites, C++26 included;
    - tick slice 5 on #565.

---

## Coverage

| Requirement (source) | Task | Test |
|---|---|---|
| K7: whole literal + offset (design K7, #562) | 2 | NS/RAW/DELIM/ODELIM/edges |
| K7 positions incl. bodies, pp args, templates, tentative (meta-plan) | 1, 2 | matrix R1-R13; BODY...TENTATIVE, STMT-NESTED |
| Investigate first, gate, limit branch (design K7) | 1, 2L | G1-G5; Task 2L pins |
| `HasCompletionPoint`, `__completion_offset`, `__is_completion` (dispatch) | 2 | MINT, CANARY, `token_completion_offset.pass.cpp` |
| `__id` mints on a flagged slice containing the cursor (slice-4 handoff) | 2 | MINT/MIDDLE/EMPTY, DEPENDENT-INST-MINT |
| Slice positions agree with tokens in completion runs | 2 | SLICEPOS |
| Raw-argument guard contract for #585 (owner) | Deviations, 1 | R17 facts table |
| NL completion and file-name completion unchanged (meta-plan pins) | 1, 2, 3 | `complete-natural-cxx29.cpp` (2 modes), AGAIN, C++29 pin twins |
| clangd filter/range from the identifier run (dispatch) | 2, 3 | `MacroStringRangeLikeIdentifier`, `MacroStringEmptyPrefix` |
| No completion in dependent invocations (design non-goal) | 2 | DEPENDENT, DEPENDENT-INST, DEPENDENT-INST-MINT |
| `format!` `{na|}` (design) | 6 | `format.cpp` cases; replay `completion-in-string` |
| `regex!` no completion (design) | 6 | `regex.cpp` STRING/PLAIN |
| No errors while completing (design) | 6 | per-example string RUNs |
| #572 | 4 | `cxx29-after-macro-invocation.cpp`, `AfterExpressionMacroInvocation` |
| #569 (both lookaheads, both modes) | 5 | `cxx29-macro-lookahead-completion.cpp`, `QualifiedTemplateArgumentKeepsContext` |
| PCH / module | 2 | `PCH/`, `Modules/macro-string-completion` |
| Evidence: fresh-process loop, gate, editor, cost (design) | 1, 2, 4, 6, 7 | loops; Task 7 Steps 2-5 |
