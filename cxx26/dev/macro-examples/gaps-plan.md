# Macro example suite, gaps plan - Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Clear every gap of the example-suite epic that slices 2-5 do not, before the papers slice (#563). Each gap is either built, or closed as a documented limit: docs plus a test that pins today's behaviour and fails if it changes. Under the owner's gap policy, a documented limit is allowed when the fix needs an API that no example requires, or when P4380R1 settles the question.

**Architecture:**
- No new API and no new record kind. The work is:
  - compiler fixes in Sema, the parser, the lexer and the constant evaluator;
  - one shared fix in the AST matcher traversal and the parent map for the clang-tidy cost (#571);
  - the raw-argument lexing guard that slice 5 defined (`MacroRawArgumentLexingScope`), built here for #585;
  - one clangd rename refusal;
  - example-header changes, tests and docs.
- The order:
  - the example headers move first (Task 1), so every later task edits the final paths;
  - the one wide rebuild is batched in Task 4 (`Sema.h`, `DiagnosticSemaKinds.td`, and `Preprocessor.h` if needed);
  - the paper-wording checks come before any code (Task 2).

**Tech Stack:**
- The C++29 fork: `-std=c++29`, P4380 expression macros, P2996 reflection, `<__meta/token_locations.h>` (`std::meta::__x`).
- clang Sema, Parse, Lex and the constant evaluator; ASTMatchers and clang-tidy; clangd rename.
- Test tools: clang lit with FileCheck and `-verify`; libc++ lit; ClangdTests, ClangTidyTests and AllClangUnitTests; the clangd replay harness; `cxx26/dev/nvim-check`; `cxx26/dev/macro-examples/measure-clangd.sh`.

**Spec:** `cxx26/dev/macro-examples/macro-examples-design.md` (approved 2026-12-13). The relevant sections:
- the G1 and G2 rows;
- the per-example sections for `bitflags!`, `grammar!`, `args!`, `json!` and `tex!`;
- "Calls I made";
- "Evidence per slice", which sets the cost bar: a clangd delta over 1 s is a performance issue decided before close.

The owner answers of 2026-12-14 override the spec where they differ (see "Deviations from the design"). P4380R1 (wg21.link/p4380r1) is cited by section.

**Issues:**
- This plan: #594.
- Epic: #565. It closes after slice 6, not here.
- Folded in: #568, #571, #573, #574, the #575 residue (whitespace-aware removal), the #576 residue (located generated code in general), #577, #578, #580, #581, #583, #584, #585, #586 (whole checklist), #587, #588, #589, ruling R19 (`sql!` keywords answer hover and go-to-definition; Task 11b), and whatever slices 2-5 park (Task 12).
- Out of scope: #566, #567.

Execution: subagent-driven (owner's choice for slice 1).

## Global Constraints

- **Scratch.** `T` = the executor's job scratch directory (never inside the repo). Scratch files, probes and logs go under `$T/...`.
- **C++29 only.**
  - Tests are `-std=c++29`.
  - libc++ example tests live under `libcxx/test/std/experimental/token-injection/`, whose `lit.local.cfg` skips other modes.
  - This plan changes no libc++ header. If a task does change one, the gate's older-mode step applies (Task 13).
- **No new API.**
  - No new name in `std`, `std::meta` or `std::meta::__x`.
  - No role kind, completion kind or legend change.
  - No new record kind, so the rule "a new record kind gets a disagreeing-expansions case, PCH and module variants and the preamble pin" does not apply.
  - New diagnostics:
    - `note_macro_step_limit` (Task 4);
    - the `bitflags!` and `json!` messages, which are example text;
    - one clangd rename refusal reason (Task 10).
- **Valid programs keep their meaning, with four deliberate exceptions:**
  1. A member call written without `!` no longer selects a member macro (#581). Such a call could only ever produce a `token_sequence` value. That includes an explicit `obj.operator@(...)` call of an operator macro.
  2. Reflection values print by name in diagnostics, in `__PRETTY_FUNCTION__` (pinned in Task 3), in clangd's hover of a `std::meta::info` value and in debug-info names (#584).
  3. A consteval block whose body already holds an error gets no second error (Task 6).
  4. A program that writes its own explicit `template <> struct std::formatter<T>` for a `bitflags!` type now gets a redefinition error, because `bitflags!` emits that explicit specialization itself (Task 2, #578). Before, the user's explicit specialization beat the header's partial one.

  Nothing else changes for a program without errors.
- **Example header paths.**
  - From Task 1 on, the headers live at `cxx26/examples/macros/include/macro_examples/<name>.h` and are included as `<macro_examples/<name>.h>`.
  - The flag `-I cxx26/examples/macros/include` is unchanged everywhere: lit RUN lines, replay `flags`, `nvim-check`, `measure-clangd.sh`, CMake.
  - Every path below uses the new layout.
- **Rebuild batching.**
  - `clang/include/clang/Sema/Sema.h`, `clang/include/clang/Basic/Diagnostic*.td` and `clang/include/clang/Lex/Preprocessor.h` are edited in Task 4 only. Each one rebuilds about 1,100 files or more.
  - A later task that cannot avoid one of these headers says so in its report and takes the extra rebuild.
  - `clang/include/clang/AST/RecursiveASTVisitor.h` is not edited (see Task 8).
  - `clang/lib/Sema/TreeTransform.h` (Task 6) is included by about 12 files and needs no batching.
- **Builds and disk.**
  - Build with `nice ninja -C <dir> -j6 <targets>`, at most `-j6`, and `-j4` when `free -g` shows under 8 GB available.
  - Never start a build while a lit run uses the compiler. Every commit changes the VCS version header, so `ninja clang` relinks `bin/clang`.
  - Check `df -h .` before a full build.
  - Prune `Output/` dirs after the gate.
  - Wipe `build-libcxx/libcxx/test/__config_cache__` before every libc++ lit run.
- **Background jobs.**
  - Wait on the PID (`while kill -0 $PID; do sleep 30; done`) or on a DONE marker the job writes to its log.
  - Never `pgrep -f` or `pkill -f`.
  - In zsh, `$VAR` is not word-split: put loops over files in a bash script.
- **Test scope per task.**
  - A task's lit run always covers the whole `clang/test/Reflection/macro-examples` dir, plus the task's own tests.
  - Replay evidence:
    - `grep -c '^done '` equals the number of scenario dirs (`ls -d cxx26/dev/clangd-replay/scenarios/*/ | wc -l`);
    - `grep FAIL` is empty;
    - the runner's exit code is unreliable.
- **Tests.**
  - Red first: every built item starts with a test that fails for the stated reason.
  - A pin of a documented limit passes before and after. Its job is to fail if the behaviour changes, and the task names the line that would fail.
  - Expected values are exact:
    - diagnostic text;
    - `{L:C-L:C}` ranges from `-fdiagnostics-print-source-range-info`;
    - `fix-it:` lines from `-fdiagnostics-parseable-fixits`;
    - completion lines;
    - LSP fields.
  - A test that pinned the old behaviour is flipped, never deleted.
  - No refusal test is flipped to success unless this plan names it (#585's `tex!(\upsilon)` case is the only one).
- **Negative checks must be able to fail.**
  - Every replay `never-contain` sits on a step that also has a `must-contain`.
  - Every `CHECK-NOT` is backed by `--implicit-check-not` or by a positive check on the same RUN.
- **Documented limit.** It has three parts:
  - a line in `cxx26/examples/macros/README.md` "Known limits", plus `clang/docs/LanguageExtensions.rst` when it is a language rule;
  - the pinning test;
  - the issue's closing comment, which says "documented limit" and names the test.

  A built item's closing comment says "built" and names its commits.
- **Commits.**
  - One per task, unless the task lists several.
  - Styled `[clang] ...`, `[clangd] ...`, `[examples] ...`, `[docs] ...`.
  - No `Co-Authored-By` or Claude trailers (owner rule).
  - Do not push until Task 13's gate is green.
- **GitHub.**
  - Always `gh ... -R spwn02/clang-cxx26`.
  - Never close an issue without advisor validation.
  - No private project names in any text.
- **Commands used throughout:**
  - clang lit: `build-llvm/bin/llvm-lit -sv <paths>`
  - libc++: `rm -rf build-libcxx/libcxx/test/__config_cache__ && libcxx/utils/libcxx-lit build-libcxx -sv --param std=c++29 <paths>`
  - ClangdTests: `nice ninja -C build-llvm -j6 ClangdTests && build-llvm/tools/clang/tools/extra/clangd/unittests/ClangdTests --gtest_filter='<filter>'`
  - clang unit tests: `nice ninja -C build-llvm -j6 AllClangUnitTests && build-llvm/tools/clang/unittests/AllClangUnitTests --gtest_filter='<filter>'`
  - clang-tools-extra (clang-tidy, clangd and the other tools, lit and unit tests): `nice ninja -C build-llvm -j6 check-clang-tools`
  - clangd lit: `build-llvm/bin/llvm-lit -sv clang-tools-extra/clangd/test`
  - replay: `bash cxx26/dev/clangd-replay/run-all.sh "$PWD/build-llvm/bin/clangd" > replay.log 2>&1`, then the two greps above
  - examples build: `nice ninja -C build-examples -j6 && ctest --test-dir build-examples --output-on-failure`
  - cost: `cxx26/dev/macro-examples/measure-clangd.sh build-llvm/bin/clangd <example> <count>`, one at a time
  - Neovim: `cxx26/dev/nvim-check/run.sh FILE OUT`, then grep `OUT` (format in `cxx26/dev/nvim-check/README.md`)
  - probe flags: `-std=c++29 -nostdinc++ -isystem libcxx/include -idirafter build-libcxx/include/c++/v1 -I cxx26/examples/macros/include -fsyntax-only`
- **Fresh-process loop** (design, "Evidence per slice": required for any parser or Sema change on injected-token paths; Tasks 4, 5, 6, 7 and the gate). A bash script, since zsh does not word-split. The tests are in-tree paths that lit discovers, run with `llvm-lit -v`, and every iteration reports its count of discovered-and-passed tests:

  ```bash
  for i in $(seq 25); do
    n=$(build-llvm/bin/llvm-lit -v <tests> 2>&1 | grep -c '^PASS: ')
    [ "$n" = <number of tests> ] || echo "FAIL $i passed=$n"
  done
  ```

  A run that discovers no tests reports `passed=0`. Expected output: nothing. The report pastes the script and its (empty) output.

## Deviations from the design

Planning on 2026-12-14 settled these. An executor reading both documents follows the plan.

- **G2 (`-Wunicode` in `tex!`).** The design documented it as a limit. Per the owner's answer, the lexer is silent about `\u`, `\U` and `\N` inside the arguments of an expression-macro invocation (#585, Task 7).
  - The mechanism is slice 5's raw-argument lexing guard (`MacroRawArgumentLexingScope`, `Preprocessor::isLexingMacroRawArgument()`), as defined in `slice-5-plan.md` and built here (ledger R10).
  - The silence covers the whole argument list, from opener to closer, typed arguments included.
  - Malformed universal-character-names that are errors (`\N{abc}`, `\u{12}`) stay errors.
  - Documented limit: tokens lexed before the parser reaches the invocation keep the warning. That covers:
    - preprocessor macro arguments;
    - anything inside a class body that is parsed after the class: member and friend function bodies, mem-initializers (`ConsumeAndStoreFunctionPrologue`, `ConsumeAndStoreUntil`), default member initializers (`ConsumeAndStoreInitializer`), default arguments of member functions, and late-parsed exception specifications. Member functions of local classes are included;
    - skimmed bodies;
    - a parameter whose first decl-specifier is ambiguous (`void g(T(a) = m!(\upsilon))`), whose default argument the declarator lookahead skips over.
- **G1 extends to member calls (#581, owner answer).**
  - `obj.m(...)`, `p->m(...)` and an implicit-`this` `m(...)` never select a member macro.
  - An explicit member call of an operator macro (`w.operator()(1, 2)`, `x.operator+(1)`) gets the same `err_operator_macro_requires_operator` as the unqualified `operator+(a, b)` already gets.
  - Operator syntax (`w(1, 2)`, `a + b`) never reaches the member-call path and is unchanged.
  - Typo correction for a call without `!` never offers a macro (#586).
- **Derived names (#573), ruling R9: documented limit (option a).** There is no `parse<rule>` reshape and no new API. Renaming a `grammar!` rule leaves its `parse_<rule>` callers behind; `args!` dashed members stay unlinked to their flags.
- **`args!` dashed flags (#573).** The design says "go-to-definition lands on the invocation and rename is refused".
  - Rename is refused (built in Task 10).
  - Go-to-definition on `o.dry_run` keeps landing in `args.h`, as the replay scenario has pinned since slice 0. A landing on the invocation would need located generated code (the #576 residue), which stays a limit.
- **`grammar!` sequences are `std::tuple`, not "a struct of its parts".** This is unchanged unless Task 9 Step B is needed for the cost bar; then it follows the design.
- **`bitflags!` formatter (#578).** The design says "a `std::formatter`". `bitflags!` now emits one explicit specialization per type, through a consteval block in its expansion (the route of P4380R1 §3.6), instead of one constrained partial specialization. The header comment that called this impossible is wrong (probe p578: it works at namespace and user-namespace scope).
- **Empty invocation (#574), ruling R8: documented limit (P4380R1 §3 call model).** `name!()` stays an empty argument list. The cost: every example keeps its `ts = ^^{}` default.
- **The three P4380 rules (#574, #578, #583) are documented, not changed:**
  - an empty invocation passes no arguments;
  - a macro body cannot inject declarations itself; its expansion can, through a consteval block;
  - a token-sequence splice does not group.
- **Second errors (#586, R3).** R3 covers a recovered invocation used as a concept's whole constraint.
  - A recovered invocation inside a nested requirement (`requires { requires m!(bad); }`) keeps its second error. Plain C++ does the same for any recovery expression there (probe pR3b: `requires { requires f("y"); }`).
  - A consteval block gets no second error after an error in its body, in plain C++ too (probe pcb: `consteval { (void)f("x"); }` gives two errors today). Two fork tests flip with it: `clang/test/SemaCXX/cxx29-token-seq.cpp` N14 and N20.
- **Reflection printing (#584), ruling R13: the broad change.**
  - It changes every diagnostic, not only macro names: `fail<^^(namespace)>` becomes `fail<^^shop>`.
  - It also changes `__PRETTY_FUNCTION__` (pinned), clangd's hover value of a `std::meta::info` and debug-info names.
  - It fixes mixed printing in one diagnostic, such as `'S<^^shop>'` beside `'const S<^^(namespace)> &'`.
- **#571, ruling R1 (revised): fixed in the shared traversal, not per check.**
  - `MatchASTVisitor` and `ParentMapContext::ParentMap::ASTVisitor` each get a `TraverseInitListExpr` override. The parent map keeps the semantic-form parent edges.
  - A per-check fix cannot remove an exponential traversal. The reviewer's measurements (depths 18/20/22/24, build-llvm):
    - a check with only a decl matcher (`readability-avoid-const-params-in-decls`) takes 0.34 / 0.58 / 2.60 / 10.98 s;
    - `bugprone-unused-raii` takes 0.99 / 4.00 / 20.11 / 78.52 s;
    - clang-query `functionDecl(hasName("main"))` takes 1.64 / 6.20 s at 22/24, and 4.46 / 18.28 s with `hasParent(translationUnitDecl())`.

## Review Focus

These are five failure modes the spec implies but no slice tests. Each has a test in its owning task.

1. **The `-Wunicode` silence leaks past the invocation, or misses its first token.**
   - `int u = count!(\upsilon); const char* s = STR(\upsilon);` on one line warns at `STR`'s argument and not in the invocation.
   - Each invocation position has `\upsilon` as the first token after the opener. That includes a statement-position invocation, whose tokens `isStartOfStmtMacroInvocation`'s lookahead lexes, and the out-of-line member and mem-initializer positions.
   - Test in Task 7.
2. **G1 for member calls through a using-declaration or a base class.**
   - `struct D : B { using B::m; constexpr int m(long) const; ... m(1) }` selects the function.
   - `E : B` with only the base's macro refuses `e.m(1)` with the G1 error.
   - Test in Task 5.
3. **A macro expansion naming an overload set inside a function template.**
   - `template <class T> int (*pick())(double) { return plain_hole!(ovl); }` resolves at instantiation.
   - So does the same body with `std::meta::expand_at_instantiation()` in the macro.
   - Test in Task 5.
4. **The stray leak note under a PCH.** A `json!` invocation from a PCH, after an earlier error, gets no "not deallocated" note. Test in Task 3 (`json-pch.cpp`).
5. **A generated declaration name whose invocation is in a header.** Renaming `o.dry_run` in the main file, where `args!` is invoked in an included header, is refused, never a partial edit. Test in Task 10 (ClangdTests).

---

## File structure

```
cxx26/examples/macros/include/macro_examples/*.h     moved (Task 1); edits in Tasks 2,3,7,9,10,11
clang/test/Reflection/macro-examples/header-names.cpp           (new, Task 1)
clang/test/Reflection/expression-macro-paper-limits.cpp         (new, Task 2: #574 #578 #583 pins)
clang/lib/AST/ExprConstant.cpp                ExtractStringFromArg (#588, Task 3)
clang/lib/AST/APValue.cpp                     APValue::printPretty, Reflection case (#584, Task 3)
clang/test/Reflection/expression-macro-id-integer.cpp           (new, Task 3)
clang/test/Reflection/reflection-print-pretty.cpp               (new, Task 3)
clang/include/clang/Sema/Sema.h               comment + pending edits (Task 4)
clang/include/clang/Basic/DiagnosticSemaKinds.td  note_macro_step_limit (Task 4)
clang/include/clang/Lex/Preprocessor.h        MacroRawArgumentLexingScope, isLexingMacroRawArgument (Task 4)
clang/lib/Sema/SemaExpr.cpp                   EvaluateMacroExpansion, BuildExpressionMacroExpansion (Task 4)
clang/test/Reflection/expression-macro-eval-failure-notes.cpp   (new, Task 4)
clang/test/Reflection/macro-examples/json-steps.cpp             (new, Task 4)
clang/lib/Sema/SemaOverload.cpp               FixOverloadedFunctionReference, BuildCallToMemberFunction,
                                              AddOverloadedCallCandidates (Task 5)
clang/test/Reflection/expression-macro-overload-set.cpp         (new, Task 5)
clang/test/Reflection/macro-examples/g1-member-calls.cpp        (new, Task 5)
clang/lib/Sema/TreeTransform.h                TransformRecoveryExpr (#589, Task 6)
clang/lib/Sema/SemaConcept.cpp, SemaReflect.cpp                 second errors (Task 6)
clang/test/Reflection/expression-macro-second-errors.cpp        (new, Task 6)
clang/test/SemaCXX/cxx29-token-seq.cpp        N14, N20 flip (Task 6)
cxx26/dev/clangd-replay/scenarios/macro-failed-raw-arg{,-unevaluated}/  (new, Task 6)
clang/lib/Parse/ParseReflect.cpp              arming the raw-argument guard (#585, Task 7)
clang/lib/Lex/Lexer.cpp                       -Wunicode group under the guard (Task 7)
clang/test/Reflection/expression-macro-raw-unicode.cpp          (new, Task 7)
clang/lib/ASTMatchers/ASTMatchFinder.cpp      MatchASTVisitor::TraverseInitListExpr (#571, Task 8)
clang/lib/AST/ParentMapContext.cpp            ParentMap::ASTVisitor::TraverseInitListExpr (#571, Task 8)
clang/unittests/ASTMatchers/ASTMatchersTraversalTest.cpp        visit-count, distinct-match, parent tests (Task 8)
clang-tools-extra/test/clang-tidy/checkers/{readability,bugprone}/*-nested-init.cpp  (new, Task 8)
clang-tools-extra/test/clang-tidy/checkers/Inputs/nested_aggregate.py               (new, Task 8)
clang-tools-extra/clangd/refactor/Rename.cpp  refusal for generated names (#573, Task 10)
clang-tools-extra/clangd/unittests/RenameTests.cpp              (Task 10)
clang/test/Reflection/expression-macro-raw-argument-split.cpp   (new, Task 10)
clang/test/Reflection/expression-macro-generated-location.cpp   (new, Task 10)
clang/test/Reflection/macro-examples/windows-macros.cpp         (new, Task 11)
clang-tools-extra/clangd/SemanticHighlighting.cpp               highlightingKindFromString (Task 11)
cxx26/dev/clangd-replay/scenarios/example-{args,grammar,bitflags}/   (Tasks 10, 11)
clang/docs/LanguageExtensions.rst, cxx26/examples/macros/README.md  (Tasks 2, 5, 7, 8, 10, 13)
```

---

### Task 0: Drift check, issue number, parked items, baselines

**Files:**
- Modify: `cxx26/dev/macro-examples/gaps-plan.md`, amendments only.

**Interfaces:**
- Consumes: the closing comments of #559, #560, #561 and #562, and the code they landed (table below).
- Produces:
  - the plan with every "Consumes" block confirmed or amended;
  - the parked-items list for Task 12;
  - the baseline numbers for Tasks 8, 9 and 13.

- [ ] **Step 1: Issue.** `gh issue view 594 -R spwn02/clang-cxx26 --json state,body`: #594 is open and its checklist lists every folded item, including the R19 line (`sql!` keyword tokens answer nothing, Task 11b).
- [ ] **Step 2: Drift check.** Read the last comment of each slice issue: `gh issue view N -R spwn02/clang-cxx26 --json comments --jq '.comments[-1].body'`. Then grep the code for each row below. Amend the consuming task where the landed name, behaviour or decision differs.

  | From | What this plan consumes | Used in | Check |
  |---|---|---|---|
  | slice 2 (#559) | the rename refusal path in `clang-tools-extra/clangd/refactor/Rename.cpp` (`macroRenameError` beside `quoteRenameError`) and its message format | Task 10 (#573) | grep; replay `example-args` rename on `o.dry_run`: if slice 2 already refuses it, Task 10 (b) only adds the pins |
  | slice 2 | the `MacroRecord` group (`-Rmacro-record`) | Tasks 10, 11 (pins that use records) | `grep -n MacroRecord clang/include/clang/Basic/DiagnosticGroups.td` |
  | slice 4 (#561) | the spike outcome: candidate (`Token::IsSlice`, split locations) or fallback | Task 10 (#575, #576) | closing comment ruling |
  | slice 4 | `std::meta::__x::__slice(token, begin, end)`, including an empty slice, and whether a fix-it `remove` takes an anchor pair whose first end is a slice | Task 10 (#575 residue) | `grep -n '__slice\|__remove' libcxx/include/__meta/token_locations.h` |
  | slice 4 | `mapRecordTokenRange(SM, LO, const Token &, const Token &)` used by diagnostics, fix-its and roles: it fixes the two #586 range items | Task 11 | `grep -rn mapRecordTokenRange clang/lib`; the tests named in Task 11 |
  | slice 2 (#559) | the rename refusal reason texts at a raw token of a failed invocation, as `slice-2-plan.md` Task 6 defines them: `macro invocation would not be updated` ... `(the invocation reported an error and the token has no record)` (status 1) and `(the invocation did not expand)` (no record) | Task 6 (raw-argument pins) | write Task 6's two `t.cpp` files (inlined there) to `$T`, replay them with the landed clangd, and record all four pins: semantic tokens, both renames, definition |
  | slice 5 (#562) | the contract of the raw-argument lexing guard that slice 5 defines and this plan builds (ledger R10): `class MacroRawArgumentLexingScope`, `Preprocessor::isLexingMacroRawArgument()`, its arming sites, and the positions lexed outside it | Task 4 (header), Task 7 (#585) | `slice-5-plan.md` "Deviations" as committed, and slice 5's closing comment; `grep -rn MacroRawArgumentLexingScope clang/` is empty (slice 5 under R10 does not build it; if it is not empty, Task 4 drops its header edit and Task 7 consumes the landed guard) |
  | slices 2-5 | the "pending Sema.h edits" list (the #559 body, extended by later slices) | Task 4 | issue bodies and closing comments |
  | slices 2-5 | items parked "for the gaps plan" | Task 12 | closing comments; `gh issue list -R spwn02/clang-cxx26 --state open --label cxx29` |

  Also check:
  - every folded issue is still open (`gh issue view N -R spwn02/clang-cxx26 --json state`); drop the parts a slice already closed and note it;
  - the headers are still in `cxx26/examples/macros/include/`;
  - the `Sema.h` comment on `BuildExpressionMacroExpansion` still says only "a RecoveryExpr of the recovery's type".
- [ ] **Step 3: Baselines.** Record these for the closing comment. Run them one at a time, with no build running.
  - `git rev-parse HEAD`, recorded as "Task 0 HEAD" (Task 13 gate step 7 diffs against it).
  - `measure-clangd.sh build-llvm/bin/clangd sql 100` and `grammar 60`.
  - For each of `readability-misleading-indentation`, `bugprone-unused-raii`, `bugprone-unused-return-value` and the decl-only `readability-avoid-const-params-in-decls`, time the check at depths 18, 20 and 22 under `timeout 300`:
    - generate the file with the generator in #571's body;
    - run `build-llvm/bin/clang-tidy --checks='-*,<check>' nestN.cpp -- -std=c++20`.
  - The large-input `measure-clangd.sh` line for all eleven examples (counts as in slice 1's cost table).
- [ ] **Step 4: Commit** the amendments, if any: `[docs] gaps plan: drift check amendments`.

### Task 1: Example headers move to `include/macro_examples/`

**Files:**
- Move (`git mv`): `cxx26/examples/macros/include/{args,bitflags,format,grammar,html,json,macro_kit,qty,regex,sql,tex,tr}.h` to `cxx26/examples/macros/include/macro_examples/`.
- Modify: every file listed by Step 2's grep. Today that is:
  - the 13 tests in `clang/test/Reflection/macro-examples/` and `Inputs/gen_large.py`;
  - the 11 replay `scenarios/example-*/t.cpp`;
  - the 12 demos in `cxx26/examples/macros/demo/`;
  - `cxx26/examples/macros/test/args_test.cpp`;
  - the 12 tests in `libcxx/test/std/experimental/token-injection/examples/`;
  - the headers' own includes;
  - `cxx26/examples/macros/README.md`;
  - whatever slices 2-5 added.
- Create: `clang/test/Reflection/macro-examples/header-names.cpp`.

**Interfaces:**
- Produces: the include spelling `<macro_examples/<name>.h>`, used by every later task. Header guards and the `-I` flag are unchanged.

- [ ] **Step 1: Failing test.** `header-names.cpp`:
  - `// REQUIRES: system-linux`, then `-verify`;
  - `#include <regex.h>` (POSIX) and `#include <macro_examples/regex.h>`;
  - `regex_t posix; (void)sizeof(posix);`;
  - the first valid `regex!` case of `regex.cpp`, copied;
  - `// expected-no-diagnostics`.

  It fails today: `<macro_examples/regex.h>` is not found, and `<regex.h>` resolves to the example, so `regex_t` is undeclared.
- [ ] **Step 2: List the users.**
  - Includes: `grep -rlE '#include ?<(args|bitflags|format|grammar|html|json|macro_kit|qty|regex|sql|tex|tr)\.h>' clang/test/Reflection cxx26/examples cxx26/dev libcxx/test/std/experimental/token-injection clang-tools-extra/clangd`.
  - Path mentions: the same names after `include/` (comments, README, `gen_large.py`).
  - Leave the design and earlier slice plans as they are (history).
- [ ] **Step 3: Move and rewrite.**
  - `git mv` the twelve headers.
  - Rewrite each include as `<macro_examples/<name>.h>`, inside the headers too: `#include <macro_examples/macro_kit.h>`.
  - Update the path mentions.
  - Replay `expect` lines that match `grammar.h` as a substring stay as they are: `never-contain grammar.h` still matches the new path.
- [ ] **Step 4: Run.**
  - The whole `clang/test/Reflection/macro-examples` dir, with the new test PASS.
  - libc++ `examples/` (cache wiped).
  - The full replay (count and FAIL greps).
  - Reconfigure and run the examples build: `cmake build-examples`, then build and ctest. Its `include_directories(include)` is unchanged.
- [ ] **Step 5: Check that can fail.** Both must hold:
  - the Step 2 include grep, with `header-names.cpp` excluded (`| grep -v '/header-names\.cpp$'`), prints nothing. That test includes POSIX `<regex.h>` on purpose;
  - `ls cxx26/examples/macros/include` prints only `macro_examples`.
- [ ] **Step 6: Commit** `[examples] Move the example headers to include/macro_examples/ so they no longer shadow system headers` (#586 item 2).

### Task 2: Paper-wording checks: #574, #578, #583

**Files:**
- Create: `clang/test/Reflection/expression-macro-paper-limits.cpp`.
- Modify: `cxx26/examples/macros/include/macro_examples/bitflags.h`:
  - the `std::formatter` partial specialization and its comment, about line 189 today;
  - the expansion in `__macro bitflags`.
- Modify: `libcxx/test/std/experimental/token-injection/examples/bitflags.pass.cpp`, `clang/test/Reflection/macro-examples/bitflags.cpp`.
- Modify: `clang/docs/LanguageExtensions.rst` (the `__macro` paragraphs), `cxx26/examples/macros/README.md` ("Limits of today's API", `bitflags!`).

**Interfaces:**
- Produces:
  - three documented P4380 rules;
  - `bitflags!` emitting `template <> struct std::formatter<T, char>` per type.
  - Task 3 edits the same header next.

The citations, recorded in the commit message and in each issue's closing comment:
- **#574**, settled by the P4380R1 §3 call model (ruling R8).
  - §3: "A macro declaration has the same shape as a C++ function or function template", and "From the call side, this macro looks like a function call".
  - The ported prototype's rule, the comment in `Parser::ParseMacroArgumentList`: "name!() is an empty argument list, never a single empty token sequence; a raw parameter that wants to permit an empty invocation declares a default argument."
- **#578**, settled by the paper.
  - §3.6: a declaration macro that returns declarations "saves otherwise having to implement macros like this as a consteval block where the macro returns an expression which itself invokes queue_injection". The paper's route to a declaration elsewhere is a consteval block in the expansion.
  - The evaluator refuses `queue_injection` from a context that is not plainly constant-evaluated.
- **#583**, settled by the paper.
  - §2: "If e is (or is convertible to) token_sequence, the tokens of e are directly inserted in place."
  - §3: typed parameters preserve expression identity: "This avoids the need to constantly parenthesize" (`id!(1 + 2) * 3 == 9`).

**Ruling R8 (controller): #574 is a documented limit.** `m!()` stays a call with no arguments.
- Why: the paper's call model makes `name!()` a call with no arguments, as `f()` is, and the prototype's author wrote that rule down deliberately. Passing one empty sequence would also make `m!()` ambiguous between `m()` and `m(token_sequence)` overloads.
- Cost: every example keeps its `ts = ^^{}` default.

- [ ] **Step 1: Pins (they pass today).** `expression-macro-paper-limits.cpp`, `-verify`, with `<__meta/token_locations.h>`, `<meta>` and `using std::meta::token_sequence;`.
  - #574:
    - `__macro m(token_sequence ts) { return ^^{ 1 }; }` with `int c = m!();` gives `expected-error {{no matching function for call to 'm'}}` and `expected-note {{candidate function not viable: requires single argument 'ts', but no arguments were provided}}`.
    - `__macro d(token_sequence ts = ^^{})`: `static_assert(d!() == 1);`.
    - `__macro two(token_sequence a, token_sequence b)` returning `a.size() * 100 + b.size()` as a constant: `static_assert(two!(x y,) == 200);` and `static_assert(two!(, z) == 1);`. An empty argument between commas is passed.
    - Fails if: `m!()` is accepted.
  - #578:
    - The issue's `mk!()` gives `expected-error {{expression macro 'mk' did not produce a token sequence}}` and `expected-note {{cannot produce an injected declaration from a non-plainly constant-evaluated context}}` and `expected-note {{in call to 'mk(}}` (probe p578: `in call to 'mk({^^(token-sequence)})'`).
    - The working route: `namespace lib { template <class T> struct tag { static constexpr int v = 0; }; }` and a declaration macro `mark!(T)` expanding to `consteval { using target = \(ts[0]); std::meta::queue_injection(^^lib, ^^{ template <> struct tag<\(^^target)> { static constexpr int v = 1; }; }); }`. Probe p578 binds the type at the outer level; a nested `\(ts[0])` does not.
    - `mark!` is used for a type at global scope, in a user namespace (`namespace app { struct A {}; mark!(A); }`) and in a class. Each gets `static_assert(lib::tag<...>::v == 1);`.
    - Fails if: the direct call starts to work (the docs would then be wrong).
  - #583:
    - `twice!` with `return ^^{ \(v) * 2 };` over a `token_sequence`: `static_assert(twice!(1 + 2) == 5);`.
    - The typed `__macro twice_typed(int v)`: `static_assert(twice_typed!(1 + 2) == 6);`.
    - `twice_paren!` with `(\(v)) * 2`: `static_assert(twice_paren!(1 + 2) == 6);`.
    - Fails if: a splice starts to group.
- [ ] **Step 2: `bitflags!` formatter (#578, built).**
  - Failing test (the ambiguity P4380R1 §2.2 warns of). In `bitflags.pass.cpp`, the program adds its own constrained formatter for any type with a `bits()` member: `template <class T> requires requires(const T& t) { t.bits(); } struct std::formatter<T, char> { ... }` (it formats as `"user"`). A non-bitflags type `user_bits` with `bits()` formats as `"user"`, and every bitflags! type still formats with the bitflags! output.
    - Today this is a compile error: `ambiguous partial specializations of 'formatter<mode>'` (probe pbfamb).
    - After the change, the explicit specialization is more specialized than either partial one, so it wins.
  - Regression guard (passes before and after): `namespace app { bitflags!(mode : std::uint8_t { r = 1, w = 2 }); }` with `assert(std::format("{}", app::mode::r | app::mode::w) == ...)`. The expected string is the one the existing global-namespace check gives for the same flags. The same at class scope: `struct K { bitflags!(kmode : std::uint8_t { r = 1 }); };` formats `K::kmode::r` like the global case (the consteval-block route works at class scope, probe p578).
  - Change: the expansion ends with `consteval { using target = \(name); std::meta::queue_injection(^^std, ^^{ template <> struct formatter<\(^^target), char> { constexpr auto parse(std::format_parse_context& c) { return c.begin(); } template <class FormatContext> auto format(\(^^target) flags, FormatContext& ctx) const { return ::bitflags_lib::write(ctx.out(), flags.bits(), \(^^target)::values_::table); } }; }); }`.
  - Delete the partial specialization and its false comment, and delete `flag_set` if nothing else uses it.
  - Every existing `std::format` check passes unchanged, byte for byte.
- [ ] **Step 3: Docs.**
  - `LanguageExtensions.rst`, after the `__macro` paragraph, one paragraph with three rules, each citing its P4380R1 section:
    - (a) `name!()` is an empty argument list; a `token_sequence` parameter needs a default (`= ^^{}`) to accept it; `name!(a,)` passes an empty last argument;
    - (b) a macro body cannot call `queue_injection`, because its evaluation is not plainly constant-evaluated; the expansion can contain a consteval block that does;
    - (c) a token-sequence splice inserts tokens without grouping; use a typed parameter or `(\(v))`.
  - README: replace the #574, #578 and #583 "No K item" lines with one "By P4380R1" list that points to these rules. Say that `bitflags!` keeps its `?:` form for loose values: a parenthesis would move its `static_assert` location from the user's first token to the header.
- [ ] **Step 4: Run.** The new test, the whole `macro-examples` dir, libc++ `examples/bitflags.pass.cpp`, and the replay `example-bitflags` scenario (full replay).
- [ ] **Step 5: Commits** `[examples] bitflags!: one std::formatter specialization per type, emitted through a consteval block (#578)` and `[docs] Three P4380 rules: empty invocation, injection from a macro, splice grouping (#574, #578, #583)`.

### Task 3: Evaluator and printing: #588, #584

**Files:**
- Modify: `clang/lib/AST/ExprConstant.cpp`. In `ExtractStringFromArg` (about line 25702 today), the character, integer and non-array pointer branches, which call `EvaluateAsRValue(Info, Arg, Val)`.
- Modify: `clang/lib/AST/APValue.cpp`. In `APValue::printPretty`, `case APValue::Reflection` (about line 1386).
- Modify: `cxx26/examples/macros/include/macro_examples/{bitflags,grammar,macro_kit}.h`, to revert `macro_kit::digits`.
- Modify tests:
  - `clang/test/Reflection/macro-examples/json.cpp` (`CASE_RECOVER` order), `json-pch.cpp`;
  - `sql.cpp` (the two `sql<^^(namespace)>` checks);
  - `clang/test/Reflection/dependent-namespace-alias-scope-errors.cpp` (the two `g<^^(namespace)>` checks).
- Create: `clang/test/Reflection/expression-macro-id-integer.cpp`, `clang/test/Reflection/reflection-print-pretty.cpp`.

**Interfaces:**
- Produces:
  - `std::meta::id`, `str_lit` and `tokenize` with a character, integer or pointer argument run no leak or uncaught-exception check on the enclosing evaluation, and give the same results as today for prvalue and glvalue arguments;
  - reflection values print by name.
- Task 4's step-limit test relies on #588.

- [ ] **Step 1: Failing tests (#588).** `expression-macro-id-integer.cpp`, FileCheck with `--implicit-check-not='not deallocated'`:
  - The issue's repro 1 gives exactly `error: use of undeclared identifier 'nosuch'` and `error: reported`.
  - A body that keeps `std::vector<int> live{1, 2, 3};` alive, calls `std::meta::id("v", live.size(), "_")`, then divides by zero gives `error: expression macro '<name>' did not produce a token sequence` and `note: division by zero`.
  - The same with a character argument (`std::meta::id("v", 'x')`), and with a non-literal `const char*` argument (`constexpr const char* p = "abc";` passed as `std::meta::id(p)`): no leak note in either.
  - In `json-pch.cpp`, a RUN through the PCH where an earlier `int x1 = zz;` precedes a failing `int g2 = json!({"a": 1, "a": 2}).member;`: `CHECK: error: use of undeclared identifier 'zz'`, then `CHECK: error: duplicate key "a"`, with `--implicit-check-not='not deallocated'` (Review Focus 4).

  All fail today with the leak note.
- [ ] **Step 1b: Results stay identical (pins, pass today and after).** In the same file, macros whose bodies hold a local of each argument type, which makes the argument a glvalue. Each result is checked by `static_assert(false, std::string_view(m!()))` and `expected-error {{static assertion failed: <text>}}`. Today's values (probe p588v):
  - glvalue `int i = 42`: `str_lit("v", i, "_")` gives `v42_`;
  - glvalue `char c = 'x'`: `str_lit("v", c)` gives `vx`;
  - glvalue `bool b = true`: `str_lit("v", b)` gives `v1`;
  - glvalue unscoped enum (`enum U { u = 5 }`, `U e = u`): `str_lit("v", e)` gives `v5`;
  - glvalue `const char* p = "abc"` (a string-literal pointer): `str_lit("v", p)` gives `vabc`;
  - prvalues `str_lit("v", 42, 'x', true, u)` give `v42x15`;
  - `std::meta::id("v", k)` with a glvalue `std::size_t k = 3`: the expansion declares `int \(std::meta::id("v", k)) = 0;` through a declaration macro, and `static_assert(std::meta::identifier_of(^^v3) == "v3");` holds;
  - `std::meta::tokenize(i)` with a glvalue `int i = 9` gives a token whose value is 9: `static_assert(t_int!() == 9)`;
  - a function parameter: `consteval auto tok(int i) { return std::meta::str_lit("v", i); }` used as `^^{ \(tok(77)) }` gives `v77`.
  
  A pointer that is not into a string literal (a heap or local array base) stays refused; only its failure note may change, and that note is pinned as it reads after the change.
- [ ] **Step 2: Implement #588.** Add a local helper used by the character, integer and non-array pointer branches:
  - `::Evaluate(Val, Info, Arg)`;
  - when `Arg->isGLValue()`: `LValue LV; LV.setFrom(Info.Ctx, Val);`, then `handleLValueToRValueConversion(Info, Arg, Arg->getType(), LV, Val)`, as `EvaluateAsRValue` does.
  
  That is `EvaluateAsRValue` without its `CheckConstantExpression`, `CheckMemoryLeaks` and `CheckUncaughtException` on the enclosing evaluation.
  
  Do not use `EvaluateInteger` or `EvaluatePointer`: both assert `E->isPRValue()`. `ActOnCXXBuiltinId` passes the arguments as written, so a variable argument is a glvalue (`DeclRefExpr 'int' lvalue`). Step 3's reverts (`i`, `k`) are such arguments.
- [ ] **Step 3: Revert the workaround.**
  - `bitflags.h`: `std::meta::id("bitflags_mask_", i, "_")`, with `i + 1` and `flags.size()` likewise.
  - `grammar.h` `node_name`: `std::meta::id("parse_node_", k)`.
  - Delete `class macro_kit::digits`, its comment, and `<limits>` if it is now unused.
  - `json.cpp` `CASE_RECOVER`: move `in_template` and `instantiated` after `good_and_bad`, the natural order. Its comment in #588 says the old order only hid the stray note.
  - README: delete the #588 line.
- [ ] **Step 4: Failing test (#584).** `reflection-print-pretty.cpp`, `-verify`:
  - Declare `template <std::meta::info R> void fail() { static_assert(R == ^^void, "fail"); }` and explicitly instantiate it for `^^shop`, `^^shop::users`, `^^int`, `^^std::vector`, `std::meta::reflect_constant(3)` and `^^::`.
  - Each gives `expected-error {{fail}}` and an `expected-note` for the instantiation note:
    - `'fail<^^shop>'`, `'fail<^^shop::users>'`, `'fail<^^int>'`, `'fail<^^std::vector>'`;
    - `'fail<^^(value)>'`, unchanged;
    - `'fail<^^::>'`.
  - Today they print `^^(namespace)`, `^^(type)`, `^^(type)`, `^^(template)`, `^^(value)` and `^^(namespace)` (probe p584c).
  - `__PRETTY_FUNCTION__` pin (the exception in Global Constraints). Declare `template <std::meta::info R> consteval std::string_view pf() { return __PRETTY_FUNCTION__; }`. Then:
    - `static_assert(false, pf<^^shop>());` gives `expected-error {{static assertion failed: std::string_view pf() [R = ^^shop]}}`;
    - `static_assert(false, pf<^^shop::users>());` gives `expected-error {{static assertion failed: std::string_view pf() [R = ^^shop::users]}}`.
    
    Today these read `[R = ^^(namespace)]` and `[R = ^^(type)]` (probe rv584).
- [ ] **Step 5: Implement #584.** For `ReflectionKind::Type`, `Declaration`, `Template` and `Namespace`, print `^^` followed by the name under the caller's `PrintingPolicy`:
  - the type's printed form;
  - `printQualifiedName` for declarations, templates and namespaces;
  - `^^::` for the global namespace.
  
  Every other kind keeps `^^(<kind>)`. Flip the four test lines: `sql<^^shop>` in `sql.cpp`, and the namespace's name in `dependent-namespace-alias-scope-errors.cpp`.
  
  Before flipping, grep `clang/test libcxx/test clang-tools-extra` for `\^\^(` and flip every pinned line that changes. `expression-macros.cpp`'s `^^(expression)` lines are of Expression kind and stay.
  
  LanguageExtensions gets one paragraph: reflections print by name in diagnostics, `__PRETTY_FUNCTION__`, clangd's hover value of a `std::meta::info` and debug-info names.
- [ ] **Step 6: Run.**
  - `nice ninja -C build-llvm -j6 clang`.
  - `clang/test/Reflection` (whole), `clang/test/SemaCXX`.
  - libc++ `examples/`, `libcxx/test/libcxx/meta` and `libcxx/test/std/experimental/reflection` (cache wiped).
  - Replay `example-sql`, `example-bitflags`, `example-grammar` (full replay).
- [ ] **Step 7: Commits** `[clang] std::meta::id with an integer argument no longer checks the caller for leaks (#588)`, `[examples] Drop macro_kit::digits now that #588 is fixed` and `[clang] Print a reflection of a type, declaration, template or namespace by name (#584)`.

### Task 4: Macro-evaluation diagnostics and the header batch

**Files:**
- Modify: `clang/include/clang/Sema/Sema.h`.
  - The comment on `BuildExpressionMacroExpansion` (about lines 17197-17210 today) says "the result is a RecoveryExpr of the recovery's type around it". Add that a `void` or placeholder-typed recovery gives an untyped `RecoveryExpr`, as `Sema::BuildExpressionMacroExpansion` does.
  - Every item on Task 0's pending `Sema.h` list.
- Modify: `clang/include/clang/Basic/DiagnosticSemaKinds.td`: `def note_macro_step_limit : Note<"the evaluation step limit is set by '-fconstexpr-steps' (currently %0)">;`.
- Modify: `clang/include/clang/Lex/Preprocessor.h`. Add the raw-argument lexing guard exactly as `slice-5-plan.md` defines it (ledger R10: slice 5 defines it and this plan builds it):
  - `class MacroRawArgumentLexingScope` with `explicit MacroRawArgumentLexingScope(Preprocessor &PP)` and `~MacroRawArgumentLexingScope()`, which increment and decrement a depth counter in `Preprocessor`;
  - `bool Preprocessor::isLexingMacroRawArgument() const`, true while the depth is above zero.
  
  Task 7 arms it and uses it. The header edit happens here so that this task's one rebuild covers it.
- Modify: `clang/lib/Sema/SemaExpr.cpp`:
  - `Sema::EvaluateMacroExpansion`, its failure branch and the located-error branch;
  - `Sema::BuildExpressionMacroExpansion`, the `note_macro_expanded_here` condition, which is `Parsed.isInvalid() || ...containsErrors()` today.
- Modify: `clang/test/Reflection/expression-macro-recover.cpp`, case 5.
- Create: `clang/test/Reflection/expression-macro-eval-failure-notes.cpp`, `clang/test/Reflection/macro-examples/json-steps.cpp`.

**Interfaces:**
- Consumes: Task 3 (#588); without it the leak note hides the step-limit note.
- Produces: `note_macro_step_limit`; `MacroRawArgumentLexingScope` and `Preprocessor::isLexingMacroRawArgument()` for Task 7.

- [ ] **Step 1: Failing tests.** `expression-macro-eval-failure-notes.cpp`, FileCheck:
  - **Step limit (#580).**
    - `__macro spin(token_sequence ts = ^^{})` looping `for (long i = 0; i < 2000000; ++i)` gives, in order:
      - `error: expression macro 'spin' did not produce a token sequence`;
      - `note: constexpr evaluation hit maximum step limit; possible infinite loop?`;
      - `note: the evaluation step limit is set by '-fconstexpr-steps' (currently 1048576)`.
    - A second RUN with `-fconstexpr-steps=5000` gives `(currently 5000)`.
    - Probe p580's `deep` (step exhaustion five calls deep, with a live vector) and `deep_id` (the same after `std::meta::id("v", live.size())`) each give the step note and the new note, with `--implicit-check-not='not deallocated'`.
  - **Floating-point overflow (pin, #580's second part).** Probe p580's `fpo` gives `note: floating point arithmetic produces an infinity`. It passes today.
  - **Lost notes (#586).** Case 5 of `expression-macro-recover.cpp` (`hard!`) changes to:
    - `expected-error {{hard failure}}`;
    - `expected-error {{expression macro 'hard' did not produce a token sequence}}`;
    - `expected-note@<the line of 1 / zero> {{division by zero}}`;
    - `expected-note {{in call to 'hard(}}`, which follows `division by zero` (reviewer's probe hard4).
    
    Rewrite its comment. Its ROLE lines stay: no roles and no recovery after an evaluation failure.
  - **Stray note (#586).** `__macro pass_int(int x) { return ^^{ \(x) + 1 }; }` with `int a = pass_int!(want3!(a b));` (`want3` as in `expression-macro-recover.cpp`):
    - only the located error;
    - `--implicit-check-not='in expansion of expression macro'`.
    
    Control on another RUN: a recovery that does not parse (#589's `err_rec`) keeps `use of undeclared identifier 'marker_def'` and `note: in expansion of expression macro 'err_rec'`.
  - **json!.** `json-steps.cpp`:
    - RUN: `%python %S/Inputs/gen_large.py json N > %t.cpp` with a lowered `-fconstexpr-steps=S`. Pick N and S so the evaluation runs out in under 2 s, and record both in the RUN line.
    - CHECK: `error: expression macro 'json' did not produce a token sequence`, the step note and the new note, with `--implicit-check-not='not deallocated'`.
    - Also re-run #580's 400-key repro by hand and paste its output into the task report.
- [ ] **Step 2: Run.** All of these fail, except the two pins (`fpo`, the control).
- [ ] **Step 3: Implement.**
  - `note_macro_step_limit`: in `Sema::EvaluateMacroExpansion`, after the evaluation's notes, when one of them has the ID `diag::note_constexpr_step_limit_exceeded`. `%0` is `getLangOpts().ConstexprStepLimit`.
  - Lost notes: in the located-error branch, when the body did not return, first emit the located diagnostics as today. Then emit the failure error at the invocation, chosen as the existing failure branch chooses it (its `Explicit` choice: `err_macro_reported_error` when the body called `std::constexpr_error_str`, otherwise `err_macro_evaluation_failed`), followed by the evaluation's own notes (those that are not part of a located record) in their recorded order. The K2/K11 rule is unchanged: an evaluation failure delivers no roles and uses no recovery.
  - Stray note: emit `note_macro_expanded_here` when the parse is invalid, or when the error count rose while the expansion was parsed (`getDiagnostics().getNumErrors()` before and after). Do not emit it merely because the result `containsErrors()`.
  - The `Sema.h` comment and the pending items.
- [ ] **Step 4: Rebuild.** `nice ninja -C build-llvm -j6 clang`. This is the wide rebuild; nothing else runs meanwhile.
- [ ] **Step 5: Run.** The new tests, `clang/test/Reflection` (whole), libc++ `examples/` and `libcxx/test/libcxx/meta`. All PASS.
  - The fresh-process loop (Global Constraints) on `expression-macro-eval-failure-notes.cpp`, `macro-examples/json-steps.cpp` and `expression-macro-recover.cpp`: `<number of tests>` is 3.
- [ ] **Step 6: Commit** `[clang] Macro evaluation failures: name -fconstexpr-steps, keep the evaluation's notes after a located error, no stray expansion note (#580, #586)`.

### Task 5: Overload paths: #587, #581, typo correction

**Files:**
- Modify: `clang/lib/Sema/SemaOverload.cpp`:
  - `Sema::FixOverloadedFunctionReference(Expr *, DeclAccessPair, FunctionDecl *)`, which ends in `llvm_unreachable("Invalid reference to overloaded function")`;
  - `Sema::BuildCallToMemberFunction` (about line 17030 today): the candidate loop over an `UnresolvedMemberExpr`, and the single-`MemberExpr` path;
  - `Sema::AddOverloadedCallCandidates(LookupResult &, ...)` (about line 14981);
  - and, if Step 4 shows a crash there, the sibling functions that switch on the same node kinds.
- Create: `clang/test/Reflection/expression-macro-overload-set.cpp`, `clang/test/Reflection/macro-examples/g1-member-calls.cpp`.
- Modify: `clang/test/Reflection/macro-examples/g1-macro-function-lookup.cpp` (typo cases), and `clang/docs/LanguageExtensions.rst`: the G1 paragraph's sentence "Not filtered yet: a member call ..." now covers member calls.

**Interfaces:**
- Consumes: G1's helpers in `SemaOverload.cpp` (`callSkipsExpressionMacros`, `callFoundOnlyExpressionMacros`) and the diagnostic `err_macro_requires_invocation` ("'%0' is an expression macro and must be invoked as %0!(...)").

- [ ] **Step 1: Failing test (#587).** `expression-macro-overload-set.cpp`, `-verify`. Declare `int ovl(int); int ovl(double);`, `__macro plain_hole(token_sequence ts) { return ^^{ \(ts[0]) }; }` and `__macro whole(token_sequence ts = ^^{}) { return ^^{ \(ts) }; }`, then:
  - `constexpr int (*q)(double) = plain_hole!(ovl);` with `static_assert(q == static_cast<int (*)(double)>(ovl));`;
  - `constexpr int (*r)(double) = &plain_hole!(ovl);` with the same assertion;
  - `void take(int (*)(double)); void g() { take(plain_hole!(ovl)); }`;
  - `int c1 = plain_hole!(ovl)(1.0);`;
  - `auto c2 = static_cast<int (*)(double)>(plain_hole!(ovl));`;
  - `int (*c3)(double) = (plain_hole!(ovl));`;
  - `int (&c4)(double) = plain_hole!(ovl);`;
  - Review Focus 3: `template <class T> int (*pick())(double) { return plain_hole!(ovl); }` with `int (*p)(double) = pick<int>();`, and the same with a `plain_hole_late` whose body calls `std::meta::expand_at_instantiation()`.
  - Member and template forms, with `struct S { int mf(int); int mf(double); };` (defined) and `template <class T> int tf(T);`:
    - `int call_m(S s) { return whole!(s.mf)(1.0); }`;
    - `int (*pt)(int) = whole!(tf<int>);`;
    - `int (S::*pm3)(double) = whole!(&S::mf);`.
  - A pin that passes today, and must not turn into a crash or an acceptance: `int (S::*pm)(double) = &whole!(S::mf);` gives the same error as plain `&(S::mf)`, `expected-error {{call to non-static member function without an object argument}}` (a parenthesized qualified name does not form a member pointer). Pin both lines.
  
  Every line except the pin crashes today (`UNREACHABLE executed at .../SemaOverload.cpp`, probes p587, p587v and the reviewer's p587). Red-first is the crash; run each case alone to see it.
- [ ] **Step 2: Failing test (#581).** `g1-member-calls.cpp`, `-verify`:
  - The issue's `S`: `__macro m(this S const&, int)` and `constexpr int m(long) const { return 2; }`.
    - `constexpr int g() const { return m(1); }`, `constexpr int h() const { return this->m(1); }` and `constexpr int k(S s) { return s.m(1); }` give `static_assert(S{}.g() == 2)` and the same for `h` and `k`.
    - Today these give "no viable conversion from returned value of type 'std::meta::token_sequence'" and "call to consteval function 'S::m' is not a constant expression" (probe p581).
  - `T` with only `__macro only(this T const&, int)`:
    - `int u() const { return only(1); }` gives `expected-error {{'only' is an expression macro and must be invoked as only!(...)}}`;
    - `int w(T t) { return t.only(1); }` gives the same.
  - The `!` forms still work: `static_assert(S{}.m!(1) == 1);`, and `t.only!(1)` likewise.
  - Same signature (a pin that passes today and is unchanged): `struct Q { __macro m(this Q const&, int); constexpr int m(int) const { return 2; } };` is refused at the declaration with `expected-error {{functions that differ only in their return type cannot be overloaded}}` and its `expected-note {{previous declaration is here}}` (probe p581, the reviewer's run). G1 does not reach it.
  - Review Focus 2:
    - `struct B { __macro m(this B const&, int) { return ^^{ 1 }; } }; struct D : B { using B::m; constexpr int m(long) const { return 2; } constexpr int g() const { return m(1); } };` gives `static_assert(D{}.g() == 2)`;
    - `struct E : B {}; int e(E x) { return x.m(1); }` gives the G1 error naming `m`.
  - Operator macros called by name (no exemption). A `W` with `__macro operator()(this W const&, int, int)` (as in `expression-macros.cpp`):
    - `static_assert(w(1, 2) == 5)` still holds (operator syntax);
    - the explicit `w.operator()(1, 2)` gives `expected-error {{'operator()' is an expression macro and can only be invoked with operator syntax}}`. Today: "invalid operands to binary expression ('std::meta::token_sequence' and 'int')".
  - `struct X { __macro operator+(this X const&, int) { return ^^{ 8 }; } };`:
    - `static_assert(X{} + 1 == 8)` still holds;
    - `X{}.operator+(1)` gives `expected-error {{'operator+' is an expression macro and can only be invoked with operator syntax}}`. Today: the same "invalid operands" error (probe rv581).
  - The non-member form, as a pin that passes today: `__macro operator+(V a, V b)` with `operator+(V{1}, V{2})` gives `expected-error {{'operator+' is an expression macro and can only be invoked with operator syntax}}` (as `expression-macros.cpp` line 378 has it).
- [ ] **Step 3: Failing test (typo).** In `g1-macro-function-lookup.cpp`:
  - `__macro one(int x)` with `int a = onee(1);` gives only `expected-error {{use of undeclared identifier 'onee'}}`. Today it says "did you mean 'one'?" and then the G1 refusal (probe ptypo).
  - Control: `int two(int); int b = twoo(1);` keeps `expected-error {{use of undeclared identifier 'twoo'; did you mean 'two'?}}` and its `expected-note {{'two' declared here}}`.
  - Control: `int c = onee!(1);` keeps `expected-error {{use of undeclared expression macro 'onee'}}`.
- [ ] **Step 4: Implement.**
  - **#587.** `FixOverloadedFunctionReference` gets a `CXXMacroInvocationExpr` case: fix its expansion by recursion, then rebuild the invocation around the fixed expansion with the new type and value kind. The node is kept, as the `ParenExpr` case keeps its node, so tools still see the invocation. `OverloadExpr::find` already looks through the node through `IgnoreParens`.
  - **#581.** In `BuildCallToMemberFunction`:
    - for a member name that is not an operator name, skip expression-macro candidates in an `UnresolvedMemberExpr`, as G1's helpers do. If every candidate was a macro, or a single `MemberExpr` names a macro, emit `err_macro_requires_invocation` at the member name and return an error;
    - for an operator name, keep macro candidates. When the selected method is an expression macro, emit `err_operator_macro_requires_operator` at the member name and return an error, as `BuildResolvedCallExpr` does for the non-member form (its `isExpressionMacro(FDecl)` block, about line 8703 today).
    
    Operator expressions reach member operators through `BuildCallToObjectOfClassType` and `CreateOverloadedBinOp`, not this path, so `w(1, 2)` and `X{} + 1` are unchanged.
  - **Typo.** `AddOverloadedCallCandidates(LookupResult &, ...)` skips macros, as G1 does for the unqualified path. The typo-correction callback used for a call without `!` rejects macro candidates.
  - LanguageExtensions: member calls are filtered; an operator macro called by name, as a member or not, gets the operator-syntax error.
- [ ] **Step 5: Rebuild and run.** `nice ninja -C build-llvm -j6 clang`. Then `clang/test/Reflection` (whole), `clang/test/SemaCXX`, `clang/test/SemaTemplate` and libc++ `examples/`. All PASS.
  - The fresh-process loop on `expression-macro-overload-set.cpp`, `macro-examples/g1-member-calls.cpp` and `macro-examples/g1-macro-function-lookup.cpp`: `<number of tests>` is 3.
- [ ] **Step 6: Commits** `[clang] Fix the crash converting a macro expansion that names an overload set (#587)`, `[clang] G1 for member calls: a call without '!' never selects a member macro (#581)` and `[clang] Typo correction does not offer an expression macro for a call (#586)`.

### Task 6: One failed invocation, one error: #589, R3, consteval block

**Files:**
- Modify: `clang/lib/Sema/TreeTransform.h`, `TreeTransform::TransformRecoveryExpr` (#589). The fallback `RecoveryExpr` in `ParseReflect.cpp` keeps all its children.
- Modify: `clang/lib/Sema/SemaConcept.cpp` (constraint satisfaction of an atomic constraint; lead below) and `clang/lib/Sema/SemaReflect.cpp` (the consteval block's `err_consteval_block_not_constexpr`, about line 3422 today).
- Create: `clang/test/Reflection/expression-macro-second-errors.cpp`.
- Create: `cxx26/dev/clangd-replay/scenarios/macro-failed-raw-arg/` and `macro-failed-raw-arg-unevaluated/` (`t.cpp`, `steps.json`, `expect` each): the quote-table pins.
- Modify: `clang/test/SemaCXX/cxx29-token-seq.cpp` (N14 and N20, about lines 475 and 564 today), and every other hit of Step 1's grep.
- Modify: `clang-tools-extra/clangd/unittests/HoverTests.cpp` (one case).

**Interfaces:**
- Produces: R3 for a top-level constraint, and no second error from a consteval block.

- [ ] **Step 1: Failing tests.** `expression-macro-second-errors.cpp`, `-verify -ferror-limit=0`, using probe pR3's `vr`, `br` and `nr` (located error; recovery `(void)0`, recovery `true`, no recovery):
  - **#589.**
    - The issue's `f1`, `f2` and `f4` with their instantiations give only `clean rec failure`, `norec failure`, `err rec failure`, and `use of undeclared identifier 'marker_def'` with its two notes.
    - Today `f2` and `f4` add `consteval-only value is only allowed in an immediate function context` at instantiation.
  - **R3.** `template <class T> concept C1 = vr!(bad1); static_assert(C1<int>);` and the same for `C2` with `br!` give only the macro's error.
    - Today they add `static assertion failed` with `because 'int' does not satisfy 'C1'` and `because substituted constraint expression is ill-formed: constraint depends on a previously diagnosed expression`.
    - `C3` (`nr!`) is unchanged: only `nr failure`.
  - **Nested pins (unchanged, as plain C++).**
    - `C4 = requires { requires nr!(bad4); }` keeps `nr failure` and `static assertion failed` with `because 'int' does not satisfy 'C4'`.
    - `C5` with `br!` also keeps `because 'br!(^^{ bad5 })' would be invalid: constraint depends on a previously diagnosed expression`.
    - Plain controls:
      - `P1 = undeclared_y` gives one error;
      - `P2 = requires { requires undeclared_x; }` gives one error;
      - `P3 = f("x")` (`bool f(int);`) gives one error plus its candidate note;
      - `P4 = requires { requires f("y"); }` gives the error, its note, `static assertion failed` and `because 'int' does not satisfy 'P4'`.
  - **Consteval block.**
    - `consteval { (void)nr!(bad6); }` gives only `nr failure`;
    - `consteval { (void)br!(bad7); }` gives only `br failure`;
    - plain `consteval { (void)f("x"); }` gives only `no matching function for call to 'f'` plus its note.
    - Today each adds `evaluating expression of a consteval block must be a constant expression` (probes pR3 and pcb).
    - Positive control: `consteval { int* p = nullptr; (void)*p; }` keeps that error and its evaluation note.
  - **Hover (ClangdTests, a pin).** In a function template, `int v = 1; return typed_fail!(v);`, where `__macro typed_fail(int x) { (void)mx::__error(std::meta::tokenize(x), "typed failure"); return ^^{ 0 }; }` reports a located error at the invocation and has no recovery. Hover on `v` inside the invocation shows the variable `v`. The fallback keeps its children, so this passes today and after.
  - **Raw arguments of a failed invocation (replay, pins that pass before and after this task).** Scenario `macro-failed-raw-arg`, its `t.cpp`:
    ```
    #include <__meta/token_locations.h>
    using std::meta::token_sequence;
    namespace mx = std::meta::__x;
    int target() { return 1; }
    __macro norec(token_sequence ts) {
      (void)mx::__error(ts[0], "norec failure");
      return ^^{ 0 };
    }
    int a = norec!(target);
    int b = target();
    template <class T> int f2() { return norec!(target); }
    int j2 = f2<int>();
    ```
    Steps and `expect` lines. The rename texts are the ones `slice-2-plan.md` Task 6 defines (this plan runs after slice 2, whose rule 3 answers first); Task 0 confirms them against the landed clangd:
    - semantic tokens (with `legend`): `must-contain 9:16:6:unknown:dependentName` and `must-contain 11:45:6`. These two and the definition pin are the ones that read the quote table (`QuoteCollector`, `VisitCXXTokenSequenceExpr`), so they are what this task must not break;
    - rename at 9:16 to `other` (status 1): `must-contain macro invocation would not be updated` and `must-contain (the invocation reported an error and the token has no record)`;
    - rename at 11:45: the same;
    - definition at 9:16: `must-contain 0 results`.
    
    A second scenario, `macro-failed-raw-arg-unevaluated`, holds the never-evaluated case. Its `t.cpp`: line 1 `#include <__meta/token_locations.h>`, line 2 `using std::meta::token_sequence;`, line 3 `int target() { return 1; }`, line 4 `__macro two(token_sequence a, token_sequence b) { return ^^{ 0 }; }`, line 5 `int a = two!(target);`, line 6 `int b = target();`. Rename at 5:14 (no record): `must-contain macro invocation would not be updated` and `must-contain (the invocation did not expand)`.
    
    For reference, before slice 2 the three renames gave `quote would not be updated ... (the token has no expansions)` (probe rv589, 2026-12-14).
  - **Existing pins.** Grep `clang/test libcxx/test` for these texts:
    - `consteval-only value is only allowed`;
    - `constraint depends on a previously diagnosed expression`;
    - `evaluating expression of a consteval block`.
    
    Each hit whose body or constraint already holds an error is flipped in this task, and the report lists them. Known today:
    - flip: `clang/test/SemaCXX/cxx29-token-seq.cpp` N14 and N20 (the bodies hold "no matching function for call"): drop their `expected-error {{evaluating expression of a consteval block must be a constant expression}}`;
    - stay: `clang/test/Reflection/define-aggregate-bitfields.cpp`, libc++ `reflection/define-aggregate.verify.cpp` (`repeat_calls`) and the `m5-...-batch16.verify.cpp` test, whose errors are evaluation notes or come from instantiation.
- [ ] **Step 2: Implement.**
  - **#589.** Keep the children; fix the instantiation, the one place the second error appears (the non-template case has none).
    - Cause: `TemplateInstantiator::TransformCXXTokenSequenceExpr` holds a `Sema::ConstevalOnlyRecorder`, which inserts the rebuilt child into `ExprEvalContexts.back().ConstevalOnly` (a `SmallPtrSet`). The pop loop in `SemaExpr.cpp` (`PopExpressionEvaluationContext`, about line 20935 today) then emits `err_expr_consteval_only_type`.
    - Fix: in `TreeTransform::TransformRecoveryExpr`, copy that set before the children are transformed, and afterwards erase every entry that was added meanwhile. A `RecoveryExpr` is never evaluated, so its children are never a consteval-only value in a runtime context.
    - Do not drop children from the fallback `RecoveryExpr` in `ParseReflect.cpp`. clangd's `QuoteCollector` and its `VisitCXXTokenSequenceExpr` highlighting read the raw argument's `CXXTokenSequenceExpr` there, and the quote-table pins above depend on it.
  - **R3.** The two forms differ in the AST (probe pR3c):
    - the macro form is `CXXMacroInvocationExpr 'bool' contains-errors` wrapping a `RecoveryExpr`;
    - plain `f("x")` is a top-level `RecoveryExpr`.
    
    Find where the plain top-level form avoids the second diagnostic. Leads:
    - `calculateConstraintSatisfaction` and the substituted atomic constraint's `containsErrors()` path that records `note_constraint_references_error`;
    - how `TreeTransform` rebuilds a `CXXMacroInvocationExpr` whose expansion is a `RecoveryExpr`.
    
    Make the wrapped form take the same path. Do not change nested requirements (the C4 and C5 pins).
  - **Consteval block.** The evaluated expression is the call of the block's closure (`ConstevalBlockDecl` → `CXXOperatorCallExpr 'void'`, probe pcb), and neither it nor the `LambdaExpr` carries body errors: `computeDependence(LambdaExpr *)` leaves them out. A body `Stmt` has no `containsErrors()`.
    - So: after a failed evaluation, before emitting `err_consteval_block_not_constexpr`, walk the closure's `operator()` body (`getLambdaCallOperator()->getBody()`) with a `RecursiveASTVisitor` that stops at the first `Expr` whose `containsErrors()` is true.
    - If it finds one, emit nothing: the body's error was already reported. Otherwise emit the error and its notes as today (the positive control).
- [ ] **Step 3: Rebuild and run.** `nice ninja -C build-llvm -j6 clang ClangdTests`. `TreeTransform.h` rebuilds about 12 files. Then:
  - `clang/test/Reflection` (whole), `clang/test/SemaTemplate`, `clang/test/SemaCXX`;
  - libc++ `libcxx/test/std/experimental/reflection` and `libcxx/test/std/experimental/token-injection` (cache wiped);
  - ClangdTests `--gtest_filter='Hover*:*Macro*'`;
  - the full replay, including the two new `macro-failed-raw-arg` scenarios;
  - the fresh-process loop on `expression-macro-second-errors.cpp` and `clang/test/SemaCXX/cxx29-token-seq.cpp`: `<number of tests>` is 2.
- [ ] **Step 4: Commits** `[clang] A failed invocation in a template reports no consteval-only value (#589)` and `[clang] No second error from a recovered invocation in a concept or from a consteval block with an error (#586)`.

### Task 7: #585: no `-Wunicode` inside invocation arguments; `tex!` accepts `\upsilon`

**Files:**
- Modify: `clang/lib/Parse/ParseReflect.cpp`, arming the guard at slice 5's sites (`slice-5-plan.md`, "Deviations", the guard ruling):
  - before `T.consumeOpen()` in `Parser::ParseMacroInvocation`, `ParseMemberMacroInvocation`, `ParseDeclMacroInvocation`, `ParseStmtMacroInvocation` and `ParseMemInitMacroInvocation` (the last for a mem-initializer invocation of an out-of-line constructor);
  - around `Parser::isStartOfStmtMacroInvocation`'s `T.consumeOpen()` and `T.skipToEnd(...)`.
- Modify: `clang/lib/Lex/Lexer.cpp`: the emission sites of the `Unicode` group (`warn_ucn_escape_no_digits`, `warn_ucn_escape_incomplete`, `warn_delimited_ucn_incomplete`, `warn_delimited_ucn_empty`, `warn_ucn_escape_surrogate`, `warn_ucn_not_valid_in_c89`, `warn_ucn_not_valid_in_c89_literal`; today in the UCN readers around `Lexer::tryReadNumericUCN` and `Lexer::tryReadNamedUCN`).
- Create: `clang/test/Reflection/expression-macro-raw-unicode.cpp`.
- Modify: `cxx26/examples/macros/include/macro_examples/tex.h` (`greek_letters` and its comment), `clang/test/Reflection/macro-examples/tex.cpp`, `libcxx/test/std/experimental/token-injection/examples/tex.pass.cpp`, the README (lexing traps), and `LanguageExtensions.rst`.

**Interfaces:**
- Consumes: Task 4's `MacroRawArgumentLexingScope` and `Preprocessor::isLexingMacroRawArgument()`, the guard `slice-5-plan.md` defines (ledger R10: this plan builds it; slice 5 does not).
- Produces:
  - no `-Wunicode` from tokens lexed between an invocation's opener and its closer;
  - the guard armed at its sites, with the contract `slice-5-plan.md` defines, for any later user of raw-argument lexing state.

- [ ] **Step 1: Failing test.** `expression-macro-raw-unicode.cpp`, `-verify`, with `__macro count(token_sequence ts = ^^{})` returning `(int)ts.size()`. Every position below is one the parser reaches directly, so it is written outside any class body.
  - Each position, with `\upsilon` as the first token after the opener, has no warning:
    - expression: `static_assert(count!(\upsilon) == 2);`, `count!(\Upsilon) == 2`, `count!(\Nu) == 2`;
    - statement, in a non-member function: `void f() { count!(\upsilon); }`;
    - declaration, at namespace scope: a declaration macro `dm!(\upsilon)` returning `^^{}`;
    - member, in a non-member function: `int use(S s) { return s.mm!(\upsilon); }` with `__macro mm(this S const&, token_sequence)`;
    - member, in an out-of-line member function body: `int S::g() const { return this->mm!(\upsilon); }`;
    - explicit template arguments: `tc!<1>(\upsilon)`;
    - mem-initializer of an out-of-line constructor, as an argument: `S2::S2() : v(count!(\upsilon)) {}`;
    - mem-initializer invocation of an out-of-line constructor (the `mem-init-macros.cpp` form): with `__macro drop(token_sequence) { return ^^{ }; }`, `S3::S3() : drop!(\upsilon), v(1) {}`.
  - Kept errors:
    - `int x = count!(\N{abc});` gives `expected-error {{'abc' is not a valid Unicode character name}}`;
    - `int z = count!(\u{12});` gives `expected-error {{universal character name refers to a control character}}`.
  - The documented limits keep `expected-warning {{\u used with no following hex digits; treating as '\' followed by identifier}}`. These tokens are lexed before the parser reaches the invocation (`slice-5-plan.md`: "lexed outside it"):
    - preprocessor macro argument: `#define ID(x) x` with `int p = ID(count!(\upsilon));`;
    - in-class member function body: `struct C1 { int f() { return count!(\upsilon); } };` (cached by `ConsumeAndStoreFunctionPrologue` and `ConsumeAndStoreUntil`);
    - in-class mem-initializer: `struct C2 { int v; C2() : v(count!(\upsilon)) {} };`;
    - default member initializer: `struct C3 { int v = count!(\upsilon); };` (`ConsumeAndStoreInitializer`);
    - default argument of a member function declared in its class: `struct C4 { void f(int a = count!(\upsilon)); };` (late-parsed; a non-member default argument is parsed directly and gets no warning, so add `void g4(int a = count!(\upsilon));` to the silent positions).
    
    - friend function defined in a class: `struct C5 { friend int ff() { return count!(\upsilon); } };`.
    
    Each is a pin. It fails if the warning goes, which would mean the limit moved and the docs are stale.
  - Review Focus 1: `#define STR(x) #x` with `int u2 = count!(\upsilon); const char* s = STR(\upsilon);` on one line gives exactly one `expected-warning` at `STR`'s argument (`expected-warning@<line>`; check the column with `-fdiagnostics-print-source-range-info` on a FileCheck RUN).
  - Today every position warns (probe p585, at columns 16 and 19).
- [ ] **Step 2: Implement.**
  - At each parse site, construct the scope just before `T.consumeOpen()`, so the first argument token is lexed inside it. Destroy it before `T.consumeClose()`, so the token after the invocation is lexed outside it: hold it in a `std::optional<MacroRawArgumentLexingScope>` and `reset()` it before the closer, or put the argument parsing in a block. Every early return destroys it (RAII).
  - In `isStartOfStmtMacroInvocation`, the scope spans `T.consumeOpen()` and `T.skipToEnd(...)`. The lookahead's tokens are cached and replayed by the real parse, so they are lexed once, inside the guard.
  - The lexer skips the `Unicode` group's diagnostics while `PP.isLexingMacroRawArgument()` is true. Errors are untouched.
  - The guard covers the whole argument list, typed arguments included. A typed argument with a malformed UCN is a C++ error anyway.
- [ ] **Step 3: `tex!`.**
  - `greek_letters` gains `"upsilon"` after `"tau"`, and the comment about `\upsilon` goes.
  - `tex.cpp`:
    - the case at about line 56 (`auto upsilon = tex!(\upsilon);` with the warning and "did you mean '\epsilon'?") becomes `constexpr double upsilon = 0.5;` and `static_assert(tex!(2 \upsilon) == 1.0);`;
    - the did-you-mean case moves to `auto bad_cmd = tex!(\thetaa);`, with `error: unknown command '\thetaa'; did you mean '\theta'?`. The WHERE range covers `\thetaa`; on a line starting `auto bad_cmd = tex!(`, that is `{L:21-L:28}`;
    - the FIXIT line follows;
    - the `BARE` completion RUN: drop `--implicit-check-not=label=upsilon` and add a `BARE:` line for `label=upsilon`, in the format of the neighbouring Greek entries;
    - fix the comment at about line 228.
  - `tex.pass.cpp`: `constexpr double upsilon = 0.25; static_assert(tex!(4 \upsilon) == 1.0);`. The libc++ suite runs with `-Werror`, so a warning that came back would fail it.
  - README: the lexing-trap line for `\u`/`\U`/`\N` now says that an invocation keeps the warning where its tokens are lexed before the parser reaches it: inside a preprocessor macro argument; anything inside a class body that is parsed after the class (member and friend function bodies, mem-initializers, default member initializers, default arguments, exception specifications); a skimmed body. Writing the definition out of line removes the warning.
  - LanguageExtensions: one sentence for the rule, and the same list of limits.
- [ ] **Step 4: Rebuild and run.** `nice ninja -C build-llvm -j6 clang`. Then:
  - the new test, the whole `macro-examples` dir, `clang/test/Lexer`, `clang/test/Preprocessor`;
  - `clang/test/Reflection/expression-macros.cpp`;
  - libc++ `examples/tex.pass.cpp` (cache wiped);
  - the full replay;
  - the fresh-process loop on `expression-macro-raw-unicode.cpp`, `macro-examples/tex.cpp`, `expression-macros.cpp` and `mem-init-macros.cpp`: `<number of tests>` is 4.
- [ ] **Step 5: Commit** `[clang] No -Wunicode inside the arguments of an expression-macro invocation; tex! accepts \upsilon (#585)`.

### Task 8: #571: clang-tidy checks exponential in initializer nesting

Ruling R1 (revised): the fix is in the shared traversal, not per check. The reviewer's numbers are in "Deviations"; a per-check fix cannot meet the issue's bar (depth 30 in under 1 s), because the traversal itself is exponential.

**Files:**
- Modify: `clang/lib/ASTMatchers/ASTMatchFinder.cpp`:
  - `MatchASTVisitor`: a `TraverseInitListExpr` override;
  - `MatchChildASTVisitor` (the `has`/`hasDescendant` visitor): the same override, so every traversal mode and every descendant matcher is covered.
- Modify: `clang/lib/AST/ParentMapContext.cpp`: `ParentMapContext::ParentMap::ASTVisitor`, a `TraverseInitListExpr` override that keeps the semantic-form parent edges.
- Create:
  - `clang-tools-extra/test/clang-tidy/checkers/Inputs/nested_aggregate.py`, printing #571's depth-N file;
  - `clang-tools-extra/test/clang-tidy/checkers/readability/misleading-indentation-nested-init.cpp`;
  - `readability/avoid-const-params-in-decls-nested-init.cpp`;
  - `bugprone/unused-raii-nested-init.cpp`;
  - `bugprone/unused-return-value-nested-init.cpp`.
- Modify: `clang/unittests/ASTMatchers/ASTMatchersTraversalTest.cpp` (three TESTs), `clang/unittests/AST/ASTContextParentMapTest.cpp` (one TEST), and the README cost paragraph.
- Not edited: `clang/include/clang/AST/RecursiveASTVisitor.h` (the contract of every visitor; editing it rebuilds most of clang), and the three checks.

**Interfaces:**
- Produces:
  - a matcher, a descendant matcher and the parent map each traverse a nested braced initializer's shared subtrees once;
  - the same set of distinct matches as today, and the same `getParents()` for every node;
  - fewer duplicate match callbacks (clang-query's "N matches" counts drop to the number of distinct nodes).

- [ ] **Step 1: Confirm the cause and record it in the task report.** What is known already (probes, 2026-12-14, build-llvm):
  - On #571's file, `clang-query` with `match integerLiteral()` reports 1532, 6140 and 24572 matches at depths 8, 10 and 12. That is about 2^depth matches for depth+1 literals, the same under `set traversal AsIs` and `IgnoreUnlessSpelledInSource`.
  - The decl-only check and the parent-map numbers in "Deviations".
  
  The cause: `RecursiveASTVisitor::TraverseInitListExpr` traverses both the syntactic and the semantic form. The outer syntactic form reaches the inner syntactic `InitListExpr`, the outer semantic form reaches the inner semantic one, and each of those again traverses both inner forms. So every level doubles the walk. Confirm this with a debugger or a counter on one depth-10 file before writing the fix.
- [ ] **Step 2: Failing tests.**
  - Unit test `ASTMatchersTraversal, NestedInitListVisitsLeavesOnce` (name free): build the depth-20 aggregate as a string and run a `MatchFinder` with a counting callback on `integerLiteral()`, in both traversal modes. Assert at most `2 * 21` callbacks; today it is about 2^20. In the same TEST, the descendant matcher (`MatchChildASTVisitor`): `initListExpr(hasDescendant(integerLiteral()))` on the depth-20 aggregate finishes with at most a linear number of child-visitor node visits (count them through a `hasDescendant(integerLiteral(<counting matcher>))` callback, or assert a wall time under 1 s); today it is exponential.
  - Unit test, a pin that passes before and after: `NestedInitListDistinctMatches`. On a depth-8 aggregate (fast today), collect the set of distinct matched node pointers for `integerLiteral()`, `initListExpr()`, `implicitValueInitExpr()`, `expr(hasParent(initListExpr()))` and `initListExpr(hasDescendant(integerLiteral()))`, in both modes. Write today's set sizes into the test, recorded with today's build in Step 2 before any fix. Also assert that every `IntegerLiteral` of the AST (found by a plain `RecursiveASTVisitor` walk) is in the `integerLiteral()` set.
  - Unit test, a pin: `struct A { int a, b; }; A x = {1};` still matches `implicitValueInitExpr()` under `TK_AsIs` (the node only the semantic form has).
  - `ASTContextParentMapTest.cpp`, a pin, as `TEST(GetParents, NestedInitListBothForms)`: in `struct P { int a; }; struct Q { P p; }; Q q = {{1}};`, the literal's `getParents()` lists both the syntactic and the semantic inner `InitListExpr`, and so does the inner semantic `InitListExpr` for the outer forms. Write the expected parent lists from today's run.
  - lit, one per check (the four in Files). Each:
    - `// RUN: %python %S/../Inputs/nested_aggregate.py 30 > %t.cpp`, then `// RUN: cat %s >> %t.cpp`;
    - the test file's own body holds one deliberate violation of its check, for example `void d(const int x);` for `readability-avoid-const-params-in-decls`, a discarded temporary of a class with a destructor for `bugprone-unused-raii`, a discarded call of a function named in `CheckedFunctions` for `bugprone-unused-return-value`, and a misleading `if`/`else` for `readability-misleading-indentation`;
    - `// RUN: clang-tidy %t.cpp --checks='-*,<check>' -- -std=c++20 2>&1 | FileCheck %s --implicit-check-not='warning:'`, with one `CHECK:` line for the deliberate warning. A run that produces nothing now fails.
  - Red-first, by hand: `timeout 120 build-llvm/bin/clang-tidy --checks='-*,bugprone-unused-raii' nest30.cpp -- -std=c++20` exits 124 today. The lit runs in this task and in the gate use lit `--timeout=120`, since `clang-tools-extra/test/lit.cfg.py` sets no per-test timeout.
- [ ] **Step 3: Implement.**
  - `MatchASTVisitor::TraverseInitListExpr(InitListExpr *S, DataRecursionQueue *Queue = nullptr)`: keep a set of the syntactic forms already traversed in this traversal (`S->isSemanticForm() ? S->getSyntacticForm() : S`, or `S` when it has no syntactic form). On the first visit, call the base `TraverseInitListExpr`. On a later visit, return without descending. The node itself is still matched: `MatchASTVisitor::TraverseStmt` calls `match(*StmtNode)` before it dispatches to `TraverseInitListExpr`.
  - `MatchChildASTVisitor`: the same, with the set local to one descendant traversal.
  - `ParentMap::ASTVisitor::TraverseInitListExpr`: on a later visit, do not descend, but keep the edges. Today `TraverseSynOrSemInitListExpr` walks both forms' children with `ParentStack.back()` set to whichever form was entered through `TraverseStmt`, so the edges from children to the semantic form are recorded only when that form is entered and descended. On the later visit, therefore:
    - the node's own edge to its parent is recorded as today (`dataTraverseStmtPre` calls `addParent` before the dispatch);
    - push the node, call `addParent` for each direct child of both forms (`getSyntacticForm()` and `getSemanticForm()` children) against it, pop, and do not traverse the children. That stays linear;
    - everything below the direct children was recorded on the first visit, on the same nodes, so `getParents()` is unchanged (the Step 2 pin).
  - Nodes that only the semantic form has (`ImplicitValueInitExpr`, `ArrayInitLoopExpr`) are reached on the first visit through the base traversal, so they are still visited.
  - If an existing ASTMatchers or clang-query test's match count changes, it is because a duplicate callback disappeared. Show the before and after distinct sets in the report before flipping it.
  - Stop and report, with the measurements, if the overrides do not make the count linear. Do not edit `RecursiveASTVisitor.h`.
- [ ] **Step 4: Numbers.** One table in the task report, before (Task 0) and after:
  - each of the four checks at depths 18, 20, 22, 25 and 50 (`timeout 300`);
  - clang-query `match functionDecl(hasName("main"))` and `match functionDecl(hasName("main"), hasParent(translationUnitDecl()))` at depths 22, 24 and 50;
  - `measure-clangd.sh build-llvm/bin/clangd sql 100`.
  
  Target: depth 30 in under 1 s for every check, and sql 100's clangd delta under 1000 ms.
- [ ] **Step 5: Rebuild and run.**
  - `nice ninja -C build-llvm -j6 clang clang-tidy clangd clang-query AllClangUnitTests ClangTidyTests ClangdTests`.
  - AllClangUnitTests `--gtest_filter='*Matcher*:*Traversal*:GetParents.*'`.
  - The full `nice ninja -C build-llvm -j6 check-clang-tools` (clang-tidy, clangd, clang-query and the other tools' lit and unit tests), with `LIT_OPTS=--timeout=120`. Every matcher client traverses differently now, so the whole suite is the check.
- [ ] **Step 6: README.** The cost paragraph gives the cause and the fix, and the `.clangd` workaround goes.
- [ ] **Step 7: Upstream.** Do not file anything upstream. Write the ready-to-file draft into the task report: the repro (the generator, depth 24), the cause (Step 1), the patch summary (three overrides, no `RecursiveASTVisitor.h` edit) and the timing table. Task 13 puts it in the closing comment.
- [ ] **Step 8: Commit** `[clang] ASTMatchers, ParentMap: traverse a nested initializer's shared subtrees once (#571)`.

### Task 9: #577: `grammar!` generated-parser cost

**Files:**
- Modify: `cxx26/examples/macros/include/macro_examples/grammar.h`: `model::expansion()` (about line 348 today, `template <class = int> auto \(fn)(std::string_view);`), the emission of `parse_node_<n>` and `parse_at`, and `node_name`.
- Modify: `clang/test/Reflection/macro-examples/grammar.cpp`, `libcxx/test/std/experimental/token-injection/examples/grammar.pass.cpp`, the README (`grammar!` limits).

**Interfaces:**
- Consumes: Task 0's `grammar 60` baseline.
- Produces: `calc::parse_<rule>` as ordinary functions (`&calc::parse_expr` without `<>`). There is no `calc::parse<rule>` (ruling R9).

- [ ] **Step 1: Failing test.** In `grammar.pass.cpp`, add `auto* fp = &calc::parse_expr; assert(fp("1+2").has_value());`. Today it fails to compile without `<>`.
- [ ] **Step 2: Step A.**
  - The macro declares `parse_<rule>` and the node parse functions as non-template functions after the forward declarations, and defines them after every struct is complete. No `template <class = int>` remains.
  - Three places change with it:
    - the node functions are member templates over `Out` today (`template <class Out> static bool parse_node_N(..., Out& out)`). The non-template version takes `type_of(r, k)` (the node's own result type) as the `out` parameter type and gets an out-of-line definition after the structs;
    - `recovery()` also emits `template <class Dependent> friend auto parse_R` for a rule that has no root. It becomes a non-template declaration too, or a recovered grammar's `parse_<rule>` keeps needing `<>` after an error. Add `auto* tp = &undefined::parse_expr;` after `grammar.cpp`'s `grammar!(undefined { ... })` case (about line 22 today) as a failing test, and the same for one rule the recovery emits without a root;
    - the header comment ("one small member function template", "(A template, so that the struct is built where it is used ...)") is rewritten to describe the new layout.
  - Behaviour is otherwise unchanged: every existing grammar test passes.
  - Measure `grammar 60` with `measure-clangd.sh`, and run `clang++ -fsyntax-only -Xclang -ftime-trace=trace.json` on the generated file.
- [ ] **Step 3: Step B, only if the delta is still 1000 ms or more.**
  - A sequence becomes a generated struct with members `p0`, `p1`, ... in order, as the design describes, replacing its `std::tuple`.
  - Remove a `std::optional` or `std::variant` level per rule where the time trace shows nesting.
  - Update the tests that walk trees (`std::get<k>(x)` becomes `x.pk`).
  - Measure again.
- [ ] **Step 4: Bar.**
  - If the delta is under 1000 ms, #577 is built.
  - If not, record the trace's top entries and park the decision in Task 12. The design's rule: a delta over 1 s is decided before close.
- [ ] **Step 5: Run.**
  - The whole `macro-examples` dir, libc++ `examples/grammar.pass.cpp`, the full replay (`example-grammar` includes completion).
  - The examples build with ctest.
  - README: delete "`&calc::parse_expr` needs `<>`" and the #577 cost sentence; record the new number.
- [ ] **Step 6: Commit** `[examples] grammar!: non-template parse functions, defined after the node types (#577)`.

### Task 10: Gap-policy items: #568, #573, #575 residue, #576 residue

**Files:**
- (a) #568:
  - `cxx26/examples/macros/include/macro_examples/json.h`: the object reader's key check and the recovery builder;
  - `clang/test/Reflection/macro-examples/json.cpp`;
  - create `clang/test/Reflection/expression-macro-raw-argument-split.cpp`.
- (b) #573:
  - `clang-tools-extra/clangd/refactor/Rename.cpp` (`renameable` or the slice-2 refusal path; `renameWithinFile`);
  - `clang-tools-extra/clangd/unittests/RenameTests.cpp`;
  - replay `scenarios/example-args/{steps.json,expect}` and `scenarios/example-grammar/{t.cpp,steps.json,expect}`.
- (c) #575 residue: `html.h` (the duplicate-attribute fix-it) and `html.cpp`'s FIXIT line; `json.cpp`, `format.cpp` and `tr.cpp` FIXIT lines stay as pins.
- (d) #576 residue:
  - `bitflags.h` (the flag reader);
  - `clang/test/Reflection/macro-examples/bitflags.cpp`;
  - create `clang/test/Reflection/expression-macro-generated-location.cpp`.
- Docs: README, LanguageExtensions (raw-argument splitting).

**Interfaces:**
- Consumes: slice 2's rename refusal path; slice 4's spike outcome and `__slice`.
- Produces: a refusal for renaming a name an expression macro generated.

- [ ] **(a) #568: documented limit, plus `json!` stops its cascade.**
  - Pin (passes today), `expression-macro-raw-argument-split.cpp`:
    - `__macro two(token_sequence a, token_sequence b)` returning `a.size() * 100 + b.size()`;
    - `static_assert(two!(std::pair<int, int>, x) == 504);`: `a` is `std :: pair < int` and the last parameter takes the rest, `int > , x`;
    - `static_assert(two!((std::pair<int, int>), x) == 1001);` (10 tokens, then `x`; probe pvals).
    
    A comment cites P4380R1 §3.6 ("automatically parsing at the comma") and §3.12, whose `split_commas` tracks only `()[]{}` depth. Fails if: the compiler starts to split by template depth.
  - Failing test (`json.cpp`). `auto j = json!({"a": 1, "b": std::pair<int, int>{1, 2}.first});` gives exactly:
    - `error: object key must be a string literal` and `error: expected ':' after key`, both at `int`;
    - a new `note: a comma inside template arguments ends a value; put the value in parentheses` at the unmatched `<`.
    
    Use `-verify` and a FileCheck RUN with `-fdiagnostics-print-source-range-info` for the columns. Today four more compiler errors follow from the recovery (probe p568): `expected '>'`, `type name requires a specifier or qualifier`, `expected expression`, `initializer list cannot be used on the right hand side of operator '>'`.
    - Change: when a key error follows a value that holds an unmatched `<`, `json!` adds the note and leaves that value out of its recovery.
    - The parenthesised form `json!({"a": 1, "b": (std::pair<int, int>{1, 2}.first)})` has `.b == 1` (libc++ `json.pass.cpp`).
  - Failing test (missing comma). `json!({"a": 1 "b": 2})` gives:
    - one `error: expected ',' between members` at `"b"`;
    - the fix-it `fix-it:"<file>":{L:C-L:C}:", "`, where C is the column of `"b"`: an insert before `"b"`, written with slice 4's `__insert_after(__slice(t, 0, 0), ", ")`;
    - the value left out of the recovery.
    
    Today it gives two `expected ')'` (probe p568, line 5). A top-level `string-literal :` in a value is a missing comma unless that `:` belongs to a `?:` at the same depth; a `cond ? "x" : "y"` value must still work (pin it in `json.pass.cpp`).
  - README: the lexing-trap line now cites the paper, and the `json!` per-example line goes.
- [ ] **(b) #573: documented limit (ruling R9), plus the refusal the design promised.**
  - Failing tests:
    - RenameTests, with a macro written in the test that declares `bool \(std::meta::id(...))` from a dashed spelling, as `args!` does:
      - renaming the generated member at a use is refused with `macroRenameError`'s format (slice 2 Task 6) and the reason text `the name was generated by an expression macro`. The location `at {1}:{2}` names the invocation's macro-name token (for `args!` in the header, that header line and column);
      - control: a member named by the user's own token (`int \(name);`) renames the token in the invocation and the uses.
    - Review Focus 5: the same with the invocation in a header and the use in the main file. Refused, no edits.
    - Unchanged pin: `RenameTests.cpp` `TokenSequenceQuoteRenameRefusals` (`__macro decl_it() { return ^^{ int made = 0; }; }`, renamed at `made`) keeps `quote would not be updated` and `declares a symbol`. The new check does not fire there, because the quote token's text is the name.
    - `json!` mapped keys: with `auto cfg = json!({"content-type": "text/html"});`, renaming `cfg.content_type` at the use is refused with the same reason (the key's spelled text `"content-type"` differs from `content_type`).
    - Replay `example-args`: a step `rename-dry-run` at line 10, column 47 (`o.dry_run`), `newName` `dry`:
      - `rename-dry-run must-contain the name was generated by an expression macro`;
      - `rename-dry-run never-contain edits`.
      
      Today it gives `1 edits | 10:47`, a rename that breaks the build (probe, 2026-12-14). Plus a step `rename-count` at `o.count`: `must-contain 2 edits`, `must-contain 6:8`, `must-contain 10:37` (passes today).
    - Replay `example-grammar` (documented limit):
      - append `auto t2 = calc::parse_term("2");` as line 13;
      - a step renaming `parse_term` there gives the refusal text;
      - the existing `rename-user-code` step keeps `must-contain 4 edits` and adds `never-contain 13:`. Renaming a rule leaves its `parse_<rule>` callers behind. That pins the limit.
  - Implement: refuse a rename when the declaration's name location is a macro-expansion location from an expression-macro expansion, and the source text at its spelling location (`Lexer::getSpelling` of the spelled token) differs from the declared name. That covers names made by `std::meta::id`, `str_lit` and `tokenize`, and leaves a literal quote token, whose text is the name, to the existing quote rule. Report through slice 2's `macroRenameError`, at the invocation's macro-name token.
  - Docs:
    - `args!`: go-to-definition lands in `args.h` and rename is refused;
    - `grammar!`: rule rename leaves `parse_<rule>` callers, and renaming `parse_<rule>` is refused;
    - the rule in general: any name a macro computes rather than copies is refused, which includes `json!`'s mapped keys (`content_type` from `"content-type"`);
    - a new API linking a made name to its source tokens is left to the papers slice (#563).

**Ruling R9 (controller): #573 is a documented limit, option (a).** There is no `parse<rule>` reshape and no new API.
- Why: the gap policy. A derived-name API is one no example requires, and a `calc::parse<calc::expr>` reshape would change the spec's `parse_<rule>` interface and every grammar test. Renaming `parse_<rule>` itself is refused (above). The gap is evidence for a derived-name API in the papers slice (#563).
- Cost: a rule rename leaves its `parse_<rule>` callers behind, and `args!` dashed members stay unlinked to their flags.

- [ ] **(c) #575 residue (whitespace-aware removal): built for `html!`'s duplicate attribute; the other removals already qualify.** `slice-4-plan.md` makes removal from the end of the previous token expressible (`__remove(__slice(prev, n, n), tok)`, n the length of `prev`).
  - The one fix-it that rewrites a neighbour is `html!`'s duplicate attribute (`html.h`, `__replace(t_[i - 1], t_[last], spelling(i - 1))`; `grep -n '__replace(t_\[i - 1\]' cxx26/examples/macros/include/macro_examples/*.h` lists only it). Failing test: `html.cpp` line 38 (`auto duplicate = html!(<p class="a" class="b"></p>);`) changes its FIXIT line from `{38:33-38:46}:"\"a\""` to `fix-it:"{{.*}}html.cpp":{38:36-38:46}:""`. Change: `mx::__remove(mx::__slice(t_[i - 1], n, n), t_[last])` with `n` the previous token's length. Applying the fix-it (`-fixit` on a copy, then `diff`) gives the same text as today's.
  - `json!` trailing comma (`__remove(t_[comma], t_[comma])`), `format!` unused named argument (`__remove(t_[a.first - 1], t_[a.last])`, from the comma) and `tr!` extra argument (`__remove(t_[a.comma], t_[a.last])`) are already pure removals that start at the comma, so they leave no stray text. Pin them as they are, as passing evidence: `json.cpp` `{26:30-26:31}:""`, `format.cpp` `{33:41-33:48}:""` and `{34:37-34:40}:""`, `tr.cpp` `{44:39-44:50}:""`. The closing comment names these lines.
  - **Ruling (writer): `html!`'s unclosed-element fix-it stays an insert-after.** `__insert_after(before, "</ul>")` inserts the end tag right after the element's last content token (`html.cpp` `{33:43-33:43}:"</ul>"`), which is the right place; an insert-before the next token would put it after any whitespace or a following sibling's tokens. Cost if wrong: one more FIXIT line flips later.
- [ ] **(d) #576 residue (located generated code in general): documented limit, plus `bitflags!` reserved names.**
  - Failing test (`bitflags.cpp`). `bitflags!(t : std::uint8_t { read = 1, bits = 2 });` gives exactly `error: flag name 'bits' is reserved by bitflags!` at `bits`, with a range covering `bits`. The flag is left out of the recovery.
    - Today: two `redefinition of 'bits' as different kind of symbol` errors, with the note `expanded from macro 'bitflags'` in the header (probe p576).
    - The reserved list is every member name the expansion declares in the generated type: read it from `__macro bitflags` (today at least `bits`, `underlying_type`, `values_`).
  - Pins:
    - `bitflags!(u : std::uint8_t { read = 1, big = 1 << 9 });` gives `{L:46-L:55}`, the range of `1 << 9` on a line laid out as in probe p576, with `error: static assertion failed due to requirement '1 << 9 == ::bitflags_lib::if_fits(1 << 9)': flag value does not fit in the underlying type`, `note: expression evaluates to '512 == -513'` and `note: expanded from macro 'bitflags'`;
    - `expression-macro-generated-location.cpp`: a macro whose quote holds `int x = undeclared_in_quote;` reports at the header line of the quote, with `note: expanded from macro '<name>'`.
  - README: the #576 lines name what K5, K6 and K9 now cover, and the limit that remains: generated tokens cannot carry a user location, and computed values have none.
- [ ] **Run.** `nice ninja -C build-llvm -j6 clangd ClangdTests`. Then:
  - ClangdTests `--gtest_filter='*Rename*'` (so `CrossFileRenameTests.*` and `TokenSequenceQuoteRenameRefusals` run), clangd lit;
  - the whole `macro-examples` dir, the new tests;
  - libc++ `examples/`;
  - the full replay.
- [ ] **Commits**, one per item: `[examples] json!: a comma inside template arguments or a missing comma is reported once (#568)`, `[clangd] Refuse to rename a name an expression macro generated (#573)`, `[examples] html!: a duplicate attribute's fix-it is a pure removal (#575)` and `[examples] bitflags!: reserved flag names are reported at the flag (#576)`.

### Task 11: The #586 checklist

**Files:**
- `cxx26/examples/macros/include/macro_examples/{macro_kit,format,regex,tr,html,args,grammar,sql,tex,qty}.h`.
- Create: `clang/test/Reflection/macro-examples/windows-macros.cpp`.
- Modify tests: `args.cpp`, `html.cpp`, `qty.cpp`, `g4-range-diagnostics.cpp`, `role-in-macro-argument.cpp`.
- `libcxx/test/std/experimental/token-injection/examples/html.pass.cpp`.
- `cxx26/dev/clangd-replay/scenarios/example-bitflags/expect`.
- `clang-tools-extra/clangd/SemanticHighlighting.cpp` (`highlightingKindFromString`) and `clang-tools-extra/clangd/unittests/SemanticHighlightingTests.cpp` (`KindsFromString`).

**Interfaces:**
- Consumes: slice 4's `mapRecordTokenRange(SM, LO, const Token &, const Token &)` (items 7 and 8).

- [ ] **1. Duplicated helpers.**
  - `is_name_start` and `is_name_char` move from `format.h`, `regex.h` and `tr.h` to `macro_kit`.
  - The placeholder rewriting that `tr.h` reimplements (`rewrite(const entry&)`) and `format.h`'s `rewrite` share one `macro_kit` function for `{name}` to `{index}` with `{{` and `}}` escapes.
  - Behaviour is unchanged: format, tr and regex lit and libc++ tests pass as they are.
  - Check: `grep -c 'consteval bool is_name_start' cxx26/examples/macros/include/macro_examples/*.h` totals 1.
- [ ] **2. `near`.**
  - Failing test `windows-macros.cpp` (`-verify`): `#define near` and `#define far` (empty, as `<windows.h>` defines them), then every example header, then `// expected-no-diagnostics`. Today it fails at the first `near` local (`grammar.h`, `tr.h`, `html.h`, `sql.h`, `tex.h`, `qty.h`).
  - Rename those locals to `nearest`.
  - Check: `grep -rnwE '(auto|view|string_view|std::size_t|int|const) near' cxx26/examples/macros/include/macro_examples` is empty. A plain `grep -rnw near` also matches comments (`macro_kit.h` about line 101, `regex.h` about lines 768 and 777).
- [ ] **3. `html!` `b` and `i`.**
  - Failing test in `html.pass.cpp`: `assert(html!(<p><b>x</b><i>y</i></p>) == "<p><b>x</b><i>y</i></p>");`, plus the matching `html.cpp` case. Today it is refused as an unknown element.
  - Add both to the inline-element table beside `em`, `strong` and `code`.
- [ ] **4. `args!` `dup_`.**
  - Failing test in `args.cpp`: a new `CASE_COMPLETE_DUP` RUN.
    - The invocation is `args!(cdup { -v --verbose "a"; -v - "b"; -n --count <N: in });`, with the completion point after `in`.
    - Checks: `DUP: COMPLETION: int{{$}}` and `--implicit-check-not="error:"`.
    - Today there is no `int` (probe pdupc4). Control: `-w - "b";` gives `int`.
  - Fix: `read_entry` resets `dup_` on every path, before `parse_entry`.
- [ ] **5. Replay negative.**
  - `example-bitflags/expect`: `completion-in-value never mask_` becomes `completion-in-value never-contain bitflags_mask_`, plus `completion-in-value must-contain insertText=read`.
  - Prove it can fail: flip `never-contain` to `must-contain` locally, see `FAIL`, revert.
- [ ] **6. `qty` negatives.**
  - RUN 8 (AFTER) moves `AFTER-NOT: reported an error` and `AFTER-NOT: error:` into `--implicit-check-not='reported an error' --implicit-check-not='error:'`.
  - RUN 9 (PREFIX) does the same with `unknown unit` and `error:`.
  - The `-NOT` lines go.
- [ ] **7. G4 range inside a preprocessor macro argument (tick, verify).**
  - Slice 4's `mapRecordTokenRange` peels macro-argument expansions.
  - Check `g4-range-diagnostics.cpp` for a case `int b = ID(span3!(alpha + beta));` (`#define ID(x) (x)`) whose FileCheck line has the error range covering `alpha + beta`, as `{L:C1-L:C2}` from the line's layout. If it is missing, add it.
  - It must pass with no code change. If it fails, it is a slice-4 regression: fix it here or park it in Task 12.
- [ ] **8. Range role across non-adjacent arguments (tick, verify).**
  - `role-in-macro-argument.cpp` must hold `#define F(a, b, c) roled2!(a c)` with `constexpr int across = F(x1, y1, z1);`, giving no role remark on that line. Use a FileCheck RUN with `--implicit-check-not='remark: macro role'` and the file's positive remarks.
  - Today, before slice 4, it gives 5 remarks covering `x1, y1, z1`. Add the case if slice 4 did not.
- [ ] **9. `Label`.**
  - Failing test: `KindsFromString` gains `{"Label", HighlightingKind::Label}`. Today the call returns `std::nullopt`.
  - Add the entry to the `highlightingKindFromString` table.
- [ ] **Run.** `nice ninja -C build-llvm -j6 ClangdTests`. Then:
  - the whole `macro-examples` dir;
  - libc++ `examples/`;
  - ClangdTests `--gtest_filter='SemanticHighlighting*'`;
  - the full replay;
  - the examples build with ctest.
- [ ] **Commits:**
  - `[examples] Shared name helpers and placeholder rewriting in macro_kit; no local named near (#586)`
  - `[examples] html! knows b and i; args! resets its duplicate flag per entry (#586)`
  - `[examples] Replay and qty negatives that can fail (#586)`
  - `[clangd] highlightingKindFromString knows Label (#586)`
  - a `[clang] ...` test commit for items 7 and 8, if they were added

### Task 11b: `sql!` keyword tokens answer nothing (ruling R19)

Ruling R19 (controller, from the slice 3 review): in `sql!`, the keyword tokens `SELECT`, `FROM`, `AS` and `WHERE` answer hover and go-to-definition, because SelectionTree gives them to an anchor expression, and the answer is a column. They must answer nothing. No new API is needed, so this is built, not a documented limit.

**Files:**
- Modify: `clang-tools-extra/clangd/Selection.cpp` (the claim logic: `SelectionVisitor::claimTokensFor`, `earlySourceRange`, and `SelectionTree::commonAncestor`'s `SelectedViaRawArgument` handling).
- Modify: `cxx26/dev/clangd-replay/scenarios/example-sql/{steps.json,expect}`; `clang-tools-extra/clangd/unittests/SelectionTests.cpp` (one TEST).

**Interfaces:**
- Consumes: slice 2's #570 change in `Selection.cpp` (`slice-2-plan.md` Task 10: the marker of a declaration invocation claims only `[callee begin, LParenLoc]` and `RParenLoc`; `earlySourceRange` and `isRawArgumentName` for raw-argument names; the class-over-constructor preference in `commonAncestor`) and slice 3's K3 alias records. Read both as landed before writing code; this task must not undo either.
- Produces: a raw-argument token of an expression-macro invocation that no expansion node maps to is claimed by no expansion node. `commonAncestor` there is the `CXXMacroInvocationExpr` (or nothing), and hover and go-to-definition return nothing.

- [ ] **Step 1: Failing tests.**
  - Replay `example-sql`, on line 5 of `t.cpp` (`auto q = sql!<^^shop>(SELECT u.name, u.age FROM users AS u WHERE ...)`), steps in the scenario's format:
    - `{"hover": true, "line": 5, "col": 24, "label": "hover-select"}` and `{"hover": true, "line": 5, "col": 45, "label": "hover-from"}`: `must-contain NOTHING`, `never-contain field`, `never-contain (timeout)`;
    - `{"request": "textDocument/definition", "line": 5, "col": 24, "label": "definition-select"}` and the same at col 45 (`definition-from`): `must-contain 0 results`.
    
    Today (probe 2026-12-16, build-llvm clangd): hover at `SELECT` shows `field name`, hover at `FROM` shows `field age`, and definition gives `1 results` at both.
  - Unchanged pins in the same scenario: `hover-age` (`field age`), `hover-table` (`struct users`), `definition-age` (`1 results`, `3:55`), the semantic tokens `5:23:6:keyword` and `5:44:4:keyword`, and slice 3's alias steps.
  - `SelectionTests.cpp`: a TEST with a small macro that returns `^^{ \(ts[2]) }` for `m!(kw kw2 x)`, where `x` names a variable. Selecting `kw` gives a common ancestor that is not the `DeclRefExpr` of `x`; selecting `x` gives that `DeclRefExpr`.
- [ ] **Step 2: Confirm the claimant.** Run the unit test setup with `--debug-only=Selection` (or a temporary `dlog`), and record which node claims `SELECT` and why: the anchor's source range starting at an earlier raw-argument token, or a split/expansion location mapped back to the whole argument range. Write it into the task report. If the claimant is the declaration marker that slice 2 already narrowed, stop and report.
- [ ] **Step 3: Implement** in the claim logic: an expansion node claims a raw-argument token only when one of its own locations (begin, end or `getLocation`/`getExprLoc`) maps to that token. A token between two mapped ends that no node maps to stays unclaimed. Keep slice 2's raw-argument-name rule and the marker narrowing as they are.
- [ ] **Step 4: Run.** `nice ninja -C build-llvm -j6 clangd ClangdTests`. ClangdTests `--gtest_filter='*Selection*:*Hover*:*XRefs*:TokenSequence*:*Rename*'`, clangd lit, the full replay. All PASS.
- [ ] **Step 5: Commit** `[clangd] Keyword tokens in a macro argument that no expansion node maps to select nothing (R19)`.

### Task 12: What slices 2-5 parked

**Files:** as each item requires.

- [ ] **Step 1.** Take Task 0's list. If it is empty, record "none parked" in the task report and skip to the next task.
- [ ] **Step 2.** For each item, apply the gap policy:
  - **build** when no new API is needed, with the same test rules (red first, exact values);
  - **documented limit** when the fix needs an API no example requires, or P4380R1 settles it (docs plus pin);
  - **an OWNER QUESTION** when it needs an API an example requires. Comment on #594 with a recommendation and wait for the answer before building.

  Items left here by this plan's own tasks are handled the same way:
  - Task 8 if no layer below `RecursiveASTVisitor.h` works;
  - Task 9 if the cost bar is missed;
  - Task 11 items 7 and 8 if they regressed.
- [ ] **Step 3.** One commit per item, in the styles above. Each item's run covers the whole `macro-examples` dir and the full replay.

### Task 13: Docs, gate, editor check, cost, close

**Files:**
- Modify: `clang/docs/LanguageExtensions.rst`, `cxx26/examples/macros/README.md`.

- [ ] **Step 1: Docs.**
  - `LanguageExtensions.rst`: check the paragraphs the earlier tasks wrote against the final behaviour:
    - the three P4380 rules;
    - G1 member calls, and the operator-syntax error for an operator macro called by name;
    - `-Wunicode`, with its list of positions that keep the warning (Task 7);
    - the step-limit note;
    - reflection printing;
    - consteval blocks and concepts with a recovered invocation;
    - raw-argument splitting.
  - README "Known limits":
    - delete every line this plan fixed: #571, #577, #580, #584, #585, #588, the `bitflags!` reserved names, the `json!` missing comma, typo correction;
    - each documented limit keeps one line with its issue number and the words "documented limit": #568, #573, #574, the #576 residue, #578, #583, and #585's positions lexed before the parser reaches the invocation;
    - check that the K-to-issue sentence still holds.
- [ ] **Step 2: Gate,** on the last commit, in this order, stopping at the first failure:
  1. `nice ninja -C build-llvm -j6`
  2. `nice ninja -C build-llvm -j6 clang-test-depends AllClangUnitTests ClangdTests ClangTidyTests clang-tidy clangd clang-query`. Check `df -h .` first.
  3. `cxx26/dev/testrun.sh check-clang` (it runs the clang unit tests too)
  4. ClangdTests (all)
  5. clangd lit
  6. The full `nice ninja -C build-llvm -j6 check-clang-tools` with `LIT_OPTS=--timeout=120`: clang-tidy, clangd, clang-query and the other tools (Task 8 changed every matcher client's traversal)
  7. libc++ `libcxx/test/std/experimental/token-injection libcxx/test/std/experimental/reflection libcxx/test/libcxx/meta` at `std=c++29`, cache wiped. Then the older-mode check: if `git diff --name-only <Task 0 HEAD>..HEAD -- libcxx/include` lists a header, run the libc++ tests that include it at `--param std=c++26` and `--param std=c++23`; otherwise record "no libc++ header changed".
  8. The full replay (count and FAIL greps).
  9. `ninja -C build-examples -t clean`, then the examples build with ctest.
  10. The fresh-process loops of Tasks 4, 5, 6 and 7, rerun on the last commit as one loop over all twelve test files (`<number of tests>` is 12; `expression-macro-recover.cpp` and the others as listed in each task, each file once). No FAIL line.

  Record each step's result for the closing comment.
- [ ] **Step 3: Vocabulary audit,** as in slice 1:
  - an include dir from `libcxx/include` plus `__config_site` and `__assertion_handler` from `build-libcxx/include/c++/v1`;
  - the draft at tag `n5050`, cloned with `--depth 1` into scratch;
  - `python3 -I libcxx/utils/vocabulary_audit.py --draft <draft> --sd6 libcxx/utils/sd6_lib_macros.txt --allow libcxx/utils/vocabulary_allowlist.txt --clang build-llvm/bin/clang++ --include <dir>`.

  Expected: `0 unexplained entries`. This plan adds no name, so any entry is a finding.
- [ ] **Step 4: Neovim check.** Run on scratch copies of these scenario files under `$T`, with one line appended at the end so no position moves. Use `cxx26/dev/nvim-check/run.sh <copy> <out>` and grep:
  - `example-tex/t.cpp` plus `double up_v = tex!(\upsilon);`: no `DIAG` with `Wunicode` or `\u used`;
  - `example-bitflags/t.cpp` plus `bitflags!(bad_t : std::uint8_t { bits = 1 });`: one `DIAG` at the appended line's `bits` with `reserved by bitflags!`;
  - `example-json/t.cpp` plus `auto split_v = json!({"a": 1, "b": std::pair<int, int>{1, 2}.first});`: the two errors of Task 10 (a) on that line, and no `DIAG` with `expected '>'` or `type name requires`;
  - `example-sql/t.cpp` plus `auto e_q = sql!<^^shop>();`: grep for `sql<^^shop>` in a `DIAG` line of the appended line, and no `^^(namespace)` anywhere.

  Each must match. The `LEGEND` line is unchanged from slice 5's closing comment.
- [ ] **Step 5: Cost.**
  - `measure-clangd.sh` for all eleven examples.
  - A table against Task 0's baselines and slice 5's closing table, plus the #571 (sql 100, per-check depths) and #577 (grammar 60) before-and-after rows.
  - Any delta over 1000 ms that is not #571 or #577 gets an issue before the close.
- [ ] **Step 6: Prune** `Output/` under `build-llvm/tools/clang/test` and `build-libcxx/libcxx/test`.
- [ ] **Step 7: Close.**
  - Ask the advisor to validate.
  - Push `cxx29`, then confirm with `git ls-remote` that the remote branch equals HEAD.
  - Then, chained with `&&`, for each folded issue:
    - a comment that says "built" (commits) or "documented limit" (docs line and pinning test), plus the ruling that decided it where there was one (R8 for #574, R9 for #573, R1 for #571, R13 for #584);
    - close it.
  - #586: tick every item and close it.
  - #571's comment carries the draft upstream report.
  - #594: comment with the gate table, Neovim results and cost table, and tick its R19 checklist line (`sql!` keyword tokens answer nothing, Task 11b), then close it.
  - Tick the gaps line on epic #565. The epic closes after slice 6.

---

## Coverage

| Item | Outcome | Task |
|---|---|---|
| #574 empty invocation | documented limit (ruling R8, P4380 §3 call model) | 2 |
| #578 injection outside the macro's scope | documented limit (P4380 §3.6) + `bitflags!` per-type formatter built | 2 |
| #583 splice grouping | documented limit (P4380 §2/§3) | 2 |
| #588 stray leak note | built + `macro_kit::digits` reverted + `json.cpp` order restored | 3 |
| #584 `^^(namespace)` in names | built (printing by name, ruling R13; `__PRETTY_FUNCTION__` pinned) | 3 |
| #580 step exhaustion message | built (`note_macro_step_limit`; leak part by #588; FP part pinned) | 4 (after 3) |
| #586 lost evaluation notes | built | 4 |
| #586 stray "in expansion" note | built | 4 |
| Pending `Sema.h` edits (stale `BuildExpressionMacroExpansion` comment + slices' list) | built | 4 |
| #587 overload-set crash | built | 5 |
| #581 G1 for member calls | built (an operator macro called by name gets the operator-syntax error) | 5 |
| #586 typo correction offers macros | built | 5 |
| #589 consteval-only second error | built (`TreeTransform::TransformRecoveryExpr`; quote-table behaviour pinned) | 6 |
| #586 concept second error (R3) | built for a whole constraint; nested requirement pinned as plain C++ | 6 |
| #586 consteval block second error | built (plain C++ too) | 6 |
| #585 `-Wunicode` in arguments | built (slice 5's guard, built in Task 4); positions lexed before the parser reaches the invocation are a documented limit | 4, 7 |
| #571 clang-tidy exponential | built in the shared traversal (ruling R1, revised) | 8 |
| #577 `grammar!` cost | built (Step A, Step B if needed), or parked in Task 12 with the trace | 9 |
| #568 template commas / missing comma | documented limit (P4380 §3.6/§3.12) + `json!` cascade fixes built | 10a |
| #573 derived names | documented limit (ruling R9, option a) + rename refusal built | 10b |
| #575 residue whitespace-aware removal | built for `html!`'s duplicate attribute; `json!`/`format!`/`tr!` already pure removals, pinned; `html!` unclosed-element insert stays (writer ruling) | 10c |
| #576 residue located generated code | documented limit + `bitflags!` reserved names built | 10d |
| #586 header move | built | 1 |
| #586 duplicated helpers | built | 11.1 |
| #586 `near` | built | 11.2 |
| #586 `html!` `b`/`i` | built | 11.3 |
| #586 `args!` `dup_` | built | 11.4 |
| #586 replay negative | built | 11.5 |
| #586 `qty` trailing `-NOT` | built | 11.6 |
| #586 G4 range in a pp-macro argument | ticked (slice 4), verified | 11.7 |
| #586 range role across arguments | ticked (slice 4), verified | 11.8 |
| #586 `Label` | built | 11.9 |
| R19 `sql!` keywords answer hover/definition | built (clangd claim logic) | 11b |
| Items slices 2-5 parked | per gap policy | 12 |
| K items | none owned; slice 5's raw-argument guard built for #585 (ledger R10) | 4, 7 |
| #566, #567 | out of scope | - |
