# Macro example suite, slice 1 - Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the macro API its three "failures and highlighting" additions: six more role kinds (K1), roles delivered when the macro reported located errors (K2), and a recovery expansion `__recover` (K11). Then update the examples that use them, so a broken invocation keeps its highlighting and stops the cascade of errors in later uses.

**Architecture:**
- The role kinds are new values of the private `__semantic_token_kind` enum. clangd maps them to six new highlighting kinds, appended after every existing legend entry.
- K2 changes which evaluation records Sema emits in the located-error branch of `Sema::EvaluateMacroExpansion`. clangd then lets a role on a token it could not resolve replace that token's modifiers.
- K11 adds a metafunction that stores a token sequence in the evaluator. Sema injects that sequence where the failed expansion would have gone; in expression position it is wrapped in a `RecoveryExpr`.
- The examples adopt the new kinds and supply recovery expansions. Their tests, replay scenarios and the Neovim check show the result.

**Tech Stack:** C++29 fork (`-std=c++29`, P4380 expression macros, P2996 reflection), `<__meta/token_locations.h>` (`std::meta::__x`), clang Sema and the constant evaluator, clangd semantic highlighting, clang lit + FileCheck, libc++ lit, ClangdTests, the clangd replay harness, `cxx26/dev/nvim-check`.

**Spec:** `cxx26/dev/macro-examples/macro-examples-design.md` (approved 2026-12-13): the "API additions" rows K1, K2 and K11, "Documented limit", "Completion while typing", "Anti-goals" and "Evidence per slice". Slice 0's plan (`slice-0-plan.md`) built the examples this plan changes; its conventions hold unless restated here.

**Issues:** slice 1 #558 (this plan), epic #565. Gaps found go to #558 as comments. Follow-ups left by slice 0's final review are in #586 and are not part of this slice.

## Global Constraints

- **C++29 only.** Tests are `-std=c++29`. libc++ example tests live under `libcxx/test/std/experimental/token-injection/`, whose `lit.local.cfg` skips other modes. `libcxx/test/libcxx/meta/token_roles.pass.cpp` carries its own `UNSUPPORTED` line.
- **New names.** The only new name is `std::meta::__x::__recover`.
  - It is declared only in `<__meta/token_locations.h>` and is not exported by `<meta>` or `import std;`. Earlier modes declare nothing.
  - It is documented in `clang/docs/LanguageExtensions.rst` as a fork extension.
- **Role kind values** (private transport ABI, explicit, never renumbered):
  - Existing: variable 0, parameter 2, field 6, class_ 8, enum_constant 11, type 13, namespace_ 14, macro 18, operator_ 20, bracket 21, label 22.
  - New in this slice: `string = 23`, `keyword = 24`, `number = 25`, `regexp = 26`, `decorator = 27`, `event = 28`.
  - Modifier bits and the completion kinds are unchanged.
- **clangd legend.**
  - The 25 existing token types keep their indices: `variable,variable,parameter,function,method,function,property,variable,class,interface,enum,enumMember,type,type,unknown,namespace,typeParameter,concept,type,macro,modifier,operator,bracket,label,comment`.
  - The new `HighlightingKind`s `String`, `Keyword`, `Number`, `Regexp`, `Decorator`, `Event` come after `InactiveCode`, at legend indices 25-30, with LSP types `string`, `keyword`, `number`, `regexp`, `decorator`, `event`.
  - `HighlightingKind::LastKind` becomes `Event`.
- **Remarks.** Transport stays the private remarks: `remark: macro role kind=K modifiers=M expansion=E` and `remark: macro completion ...`, whose formats are unchanged.
- **Valid programs keep their meaning.**
  - A program with no located error compiles exactly as before, whether or not it calls `__recover`.
  - Existing macros behave exactly as before. The one change: an invocation that reports a located error now also delivers its roles.
  - When two expansions disagree on a token's role, clangd shows no role. That rule also holds when one of them failed.
- **Which failures K2 and K11 cover.** Both apply only when all of these hold:
  - the macro body returned a token sequence;
  - it reported at least one located error (`mx::__error`);
  - it did not fail otherwise.

  An evaluation failure (the body did not return) delivers no roles and uses no recovery. Completion candidates are never delivered from a failed expansion.
- **Examples.**
  - Examples are user code in the global namespace and use the fork API only through `#include <__meta/token_locations.h>` and `namespace mx = std::meta::__x;`.
  - The completion practice is unchanged: when `macro_kit::completing(ts)` is true, a macro reports no `mx::__error` (so it never needs a recovery there).
- **Builds and disk.**
  - Build with `nice ninja -C build-llvm -j6 <targets>`, never more than `-j6`.
  - Never rebuild the compiler while a lit run uses it.
  - Prune `Output/` dirs after the gate, and check `df -h /home` before a full build.
  - Wipe `build-libcxx/libcxx/test/__config_cache__` before every libc++ lit run.
- **Commits.** One per task, styled `[clang] ...` / `[clangd] ...` / `[examples] ...`, with no `Co-Authored-By` or Claude trailers (owner rule). Do not push until Task 7's gate is green.
- **GitHub.** Always `gh ... -R spwn02/clang-cxx26`. No private project names in issue text. Never close an issue without advisor validation.
- **Commands used throughout:**
  - clang lit: `build-llvm/bin/llvm-lit -sv <paths>`
  - libc++: `rm -rf build-libcxx/libcxx/test/__config_cache__ && libcxx/utils/libcxx-lit build-libcxx -sv --param std=c++29 <paths>`. Run `nice ninja -C build-libcxx -j6 cxx-test-depends` first when `libcxx/include` changed.
  - ClangdTests: `nice ninja -C build-llvm -j6 ClangdTests && build-llvm/tools/clang/tools/extra/clangd/unittests/ClangdTests --gtest_filter='<filter>'`
  - clangd lit: `build-llvm/bin/llvm-lit -sv clang-tools-extra/clangd/test`
  - replay: `bash cxx26/dev/clangd-replay/run-all.sh "$PWD/build-llvm/bin/clangd" 2>&1 | grep -E 'FAIL|PASS'`. Its exit code is unreliable; grep for `FAIL`.
  - examples build: `nice ninja -C build-examples -j6 && ctest --test-dir build-examples --output-on-failure`
  - Neovim: `cxx26/dev/nvim-check/run.sh FILE OUT`, then grep `OUT` (format in `cxx26/dev/nvim-check/README.md`).
- **Negative checks must be able to fail.**
  - Every `never-contain` replay line sits on a step with a matching `must-contain`.
  - Every `CHECK-NOT` is backed by `--implicit-check-not` or by a positive check on the same RUN.
  - A test that pinned the old behaviour is flipped, never deleted.

## Deviations from the design

Planning on 2026-12-14 settled these. An executor reading both documents follows the plan:

- **K2 "roles and references":** slice 1 delivers roles only. References do not exist until K3 (slice 2), which must use the same delivery rule.
- **K2/K11 trigger:** both are limited to located errors, and only when the body returned. A body that ends with only `std::constexpr_error_str` keeps today's behaviour: "reported an error", no roles, no recovery. The design defines both additions by "the macro reported located errors".
- **What K11 gains in expression position:** clang already reports nothing more after a failed initializer (probe 2026-12-14: `std::string s = html!(<ul></ol>); s.size();`, `auto cfg = json!({"a": 1, "a": 2}); cfg.a` and `static_assert(tex!(\frac{1}{0}) == 1.0)` each give only the located error). Declaration macros do cascade (`t`, `calc` undeclared). So for `html!`, `json!` and `tex!`, K11 makes clang parse the C++ inside the invocation: holes and value expressions are highlighted and hoverable, and their real errors are reported. `json!` therefore recovers its value expressions, not a partial object.
- **K11 in expression position:** the parsed recovery expression is wrapped in a `RecoveryExpr` of its own type, so the enclosing expression is not checked again. `static_assert(tex!(\frac{1}{0}) == 1.0)` gives only the located error, never a second, misleading "static assertion failed".
  - A variable declared with a type (`std::string s = html!(...)`) keeps it.
  - One declared `auto` is marked invalid by clang (`SemaDecl.cpp`: an initializer that contains errors), so later uses report nothing and its hover shows no type.
  - This follows the design's anti-goal "show nothing, never a guess": a recovered value is a guess. The holes inside the recovery are still parsed, highlighted and hoverable.
- **K11 positions:** recovery is used for expression, declaration and statement invocations. Member-call, operator and mem-initializer invocations ignore it and keep today's behaviour; no example uses them that way.
- **K1 in the examples:**
  - Adopters: `sql!`, `json!`, `qty!`, `tex!`, `regex!` and `grammar!`.
  - No new kind for `html!` (tags `class`, attributes `field`: owner decisions), `format!`, `tr!`, `args!` or `bitflags!`. `format!` needs positions inside the string (K5, slice 4) before it can mark specs.
  - `decorator` and `event` have no example user. They are added because K1 is defined as the set of LSP standard types clangd's legend lacks, and are tested generically.
- **K11 in the examples:** `html!`, `json!`, `tex!`, `bitflags!`, `grammar!` and `args!` supply one (the design's "needed by" list).
  - `sql!` does not: it is not on the design's K11 list, and its `{expr}` parameters stay unparsed on an error, as today.
  - `format!`/`println!`, `tr!`, `qty!` and `regex!` do not either. Their argument expressions stay unparsed on an error, as today.
- **clangd:** a role on a token whose AST kind is `Unknown` replaces that token's modifiers instead of adding to them. Without this, K2 would show `class:dependentName` on a tag of a broken `html!`.
- **ClangdTests:** slice 0's plan said per-example ClangdTests start in slice 1. Per-example editor coverage stays in the replay scenarios and the Neovim check, which use the real headers. ClangdTests get the generic K1/K2/K11 cases.

## Review Focus

1. **A located error in an invocation inside a function template** that waits for instantiation (`std::meta::expand_at_instantiation()`). At `tpl<int>`, the error is reported once, the roles are delivered, and the recovery is used. A later use inside the template gives no further error. Test in Task 3.
2. **A located error in an invocation written inside a preprocessor macro argument** (`ID(fail!(tok))`). The roles are delivered at the spelled tokens, as on success (slice-0 Task 5a mapping). Test in Task 2.
3. **A recovery expansion that does not parse** (`__recover(^^{ 1 + })`). The parse error is reported normally with the "expanded here" note, there is no second recovery and no crash. Test in Task 3.
4. **A macro that calls `__recover` but reports no error.** The program means exactly what it meant without the call. The examples' libc++ run tests pass unchanged after Tasks 5 and 6. Tests in Tasks 3, 5 and 6.
5. **An example macro included from a PCH that reports an error.** It gets the same roles and recovery as without the PCH. Test in Task 5 (`json-pch.cpp`).

---

## File structure

```
libcxx/include/__meta/token_locations.h          K1 enum values; K11 __recover
libcxx/include/__meta/metafunction_ids.h         __metafn_macro_recover (appended)
clang/lib/AST/ExprConstantMeta.cpp               role kind bound 22 -> 28; macro_recover table entry
clang/include/clang/AST/Metafunction.h           Metafunction::isMacroRecover()
clang/lib/AST/ExprConstant.cpp                   EvalInfo::MacroRecoveryExpansion; native __recover; EvaluateMacroBody out-param
clang/include/clang/AST/Expr.h                   Expr::EvaluateMacroBody signature
clang/lib/Sema/SemaExpr.cpp                      K2 role delivery; K11 recovery in EvaluateMacroExpansion and its callers
clang/include/clang/Sema/Sema.h                  EvaluateMacroExpansion / EvaluateMacroInvocation signatures
clang-tools-extra/clangd/SemanticHighlighting.{h,cpp}   six kinds, names, LSP types, role mapping, Unknown-replaces-modifiers
clang-tools-extra/clangd/Diagnostics.cpp         role kind bound 22 -> 28
clang/test/Reflection/expression-macro-role-kinds.cpp          (new, Task 1)
clang/test/Reflection/expression-macro-roles-on-failure.cpp    (new, Task 2)
clang/test/Reflection/expression-macro-recover.cpp             (new, Task 3)
clang-tools-extra/clangd/unittests/SemanticHighlightingTests.cpp  K1/K2/K11 cases
cxx26/examples/macros/include/{sql,json,qty,tex,regex,grammar}.h   K1 (Task 4)
cxx26/examples/macros/include/{html,json,tex}.h                    K11 (Task 5)
cxx26/examples/macros/include/{bitflags,grammar,args}.h            K11 (Task 6)
clang/test/Reflection/macro-examples/*.cpp, cxx26/dev/clangd-replay/scenarios/example-*/expect
clang/docs/LanguageExtensions.rst, cxx26/examples/macros/README.md   (Task 7)
```

The example lit tests' RUN flags are as in slice 0: `-I %S/../../../../cxx26/examples/macros/include` plus the usual `-nostdinc++ -isystem ... -idirafter ...`. New tests directly under `clang/test/Reflection/` copy the RUN lines of `expression-macro-token-roles.cpp`.

---

### Task 1: K1 - six more role kinds

**Files:**
- Modify: `libcxx/include/__meta/token_locations.h` (enum `__semantic_token_kind`, after `label = 22`)
- Modify: `clang/lib/AST/ExprConstantMeta.cpp` (`macro_token_role`: `Kind > 22`)
- Modify: `clang-tools-extra/clangd/SemanticHighlighting.h` (`HighlightingKind`), `SemanticHighlighting.cpp` (`macroRoleKind`, `operator<<`, `highlightingKindFromString`, `toSemanticTokenType`), `Diagnostics.cpp` (`Kind <= 22`)
- Test: `libcxx/test/libcxx/meta/token_roles.pass.cpp`, `clang/test/Reflection/expression-macro-role-kinds.cpp`, `clang-tools-extra/clangd/unittests/SemanticHighlightingTests.cpp`

**Interfaces:**
- Produces:
  - `mx::__semantic_token_kind::{string, keyword, number, regexp, decorator, event}` with values 23-28.
  - clangd `HighlightingKind::{String, Keyword, Number, Regexp, Decorator, Event}`, sent as LSP `string`, `keyword`, `number`, `regexp`, `decorator`, `event`. Tasks 4-7 rely on these names in replay and Neovim output.

- [ ] **Step 1: Write the failing tests.**
  - `token_roles.pass.cpp`: `static_assert`s for all six values (`string` 23 ... `event` 28), plus a `__macro` that roles one token with each new kind and returns `^^{ 7 }`, checked by `static_assert(... == 7)`.
  - `expression-macro-role-kinds.cpp` has three RUN lines, in the style of `expression-macro-token-roles.cpp`:
    - with `-Rmacro-role`, six invocations each give `remark: macro role kind=23 modifiers=0` ... `kind=28`, checked with `--implicit-check-not='remark: macro role'`;
    - an invocation that passes `static_cast<mx::__semantic_token_kind>(29)` fails as kind 23 does today: `error: expression macro 'k29' did not produce a token sequence` with the note `subexpression not valid in a constant expression`;
    - `-verify` for the file's errors.
  - ClangdTests:
    - `SemanticHighlighting.MacroRoleKinds`: one token per new kind via `__role` (as in `MacroRoleTable`, using `useRealLibcxx`) has `HighlightingKind` `String` ... `Event`.
    - `SemanticHighlighting.LegendIndicesStable`: `toSemanticTokenType(HighlightingKind(I))` for `I` in `0..LastKind` equals, in order, the 25 types listed in Global Constraints followed by `string,keyword,number,regexp,decorator,event`.
    - `highlightingKindFromString("Keyword") == HighlightingKind::Keyword`, and the same for each new name.
- [ ] **Step 2: Run them.** All fail: kind 23 aborts the evaluation, and the clangd kinds do not exist (compile error).
- [ ] **Step 3: Implement.**
  - Add the six enumerators with explicit values, and extend the header comment.
  - Change the evaluator bound to `Kind > 28` and clangd's bound to `Kind <= 28`.
  - Append the six `HighlightingKind`s after `InactiveCode`, set `LastKind = Event`, and add their cases to every switch and the name table. `macroRoleKind` maps 23-28.
  - Check every use of `LastKind` and `InactiveCode` in clangd (`ClangdLSPServer.cpp` legend loop, `SemanticHighlighting.cpp` filter array, `SemanticHighlightingTests.cpp:1437`) for an assumption that `InactiveCode` is last, and fix any you find.
- [ ] **Step 4: Rebuild and run.**
  - `nice ninja -C build-llvm -j6 clang ClangdTests clangd`
  - lit on the new test and `clang/test/Reflection`, ClangdTests `--gtest_filter='SemanticHighlighting*'`, clangd lit, and libc++ `libcxx/test/libcxx/meta`.

  All PASS. `clang-tools-extra/clangd/test/initialize-params.test` checks only the first type and still passes.
- [ ] **Step 5: Commit** `[clang] Six more macro role kinds: string, keyword, number, regexp, decorator, event (K1)`.

### Task 2: K2 - roles survive a macro-reported error

**Files:**
- Modify: `clang/lib/Sema/SemaExpr.cpp` (`Sema::EvaluateMacroExpansion`, the `LocatedError` branch, about line 8510)
- Modify: `clang-tools-extra/clangd/SemanticHighlighting.cpp` (role application loop, about line 1378: `Existing->Modifiers = ...`)
- Test: `clang/test/Reflection/expression-macro-roles-on-failure.cpp` (new), `clang/test/Reflection/macro-examples/sql-module.cppm` (a failing case); flip `clang/test/Reflection/expression-macro-token-roles.cpp` (`failed_with_role`, `ROLE-NOT` at line 33); ClangdTests `SemanticHighlighting.MacroRoleTable` (the `failed` token)
- Flip: every example lit RUN whose prefix (`FAILROLE`, `FAILROLE2`, ...) checks that roles are missing after a located error (`clang/test/Reflection/macro-examples/*.cpp`). Also the replay before-pictures `unknown:dependentName` in `example-html` (`5:24:2`), `example-qty` (`8:31:2`), `example-tex` (`7:40:4`), `example-tr` (`5:30:8`) and `example-sql` (`6:25:6`, `6:37:4`), with their comments.

**Interfaces:**
- Consumes: nothing new.
- Produces: in the located-error branch, when `Result.isTokenSequence()` (the body returned), every `remark_macro_role` note is emitted after the located diagnostics, with `MacroRoleExpansionID`, as on success.
  - Completion remarks are still skipped.
  - When the body did not return, nothing changes.
  - In clangd, a role on a token whose kind is `HighlightingKind::Unknown` sets the token's modifiers to the role's (masked by the filter). Elsewhere the role's modifiers are still added.

- [ ] **Step 1: Write the failing tests.** `expression-macro-roles-on-failure.cpp`, RUN with `-Rmacro-role` and FileCheck, plus a `-verify` RUN:
  - A role on `ts[0]`, then `mx::__error(ts[0], "reported")`, then the body returns `^^{ 0 }`. Expect the error line, then `remark: macro role kind=13 modifiers=0` at the same token.
  - The same, but after the error the body divides by zero in a `constexpr int` (no return). Expect the error and no role.
  - A role, then `std::constexpr_error_str("declined")`, no located error. Expect `expression macro '...' reported an error` and no role.
  - Completion: `__complete` records only at the completion token, so this case is a `-Xclang -code-completion-at=%s:<line>:<col>` RUN copied from `clang/test/CodeCompletion/cxx29-macro-supplied-completion.cpp`. A macro adds a candidate at the completion token and reports a located error. The candidate's label is absent from the completion output (`--implicit-check-not=<label>` with a positive on another candidate of the run).
  - `#define ID(x) x` and `int z = ID(fail_role!(tok));`. The role is at the spelled `tok` (column pinned).
  - Order: with a located warning and a note before the error, the role remark comes after all three.

  Use `--implicit-check-not='remark: macro'` on the remark RUN. Flip `failed_with_role`: replace `ROLE-NOT: remark: macro role` with the role line. In `MacroRoleTable`, `failed` becomes `HighlightingKind::Type`, with the `DependentName` bit clear.

  `clang/test/Reflection/macro-examples/sql-module.cppm`: an invocation of the module's `sql!` with an unknown column delivers the roles set before the error (`-Rmacro-role`, positions pinned).

  Add a ClangdTests case `MacroRoleFailedDisagrees`: one shared token is roled `type` by a failed expansion and `variable` by a valid one. Expect no role, so the token keeps its AST kind.
- [ ] **Step 2: Run them.** The new and flipped tests fail. Run `build-llvm/bin/llvm-lit -sv clang/test/Reflection/macro-examples` to list the example RUNs that will flip in Step 5.
- [ ] **Step 3: Implement** the two changes above. Nothing else in the branch changes: the located diagnostics keep their order, and no generic call-site error is added.
- [ ] **Step 4: Rebuild and run** `nice ninja -C build-llvm -j6 clang ClangdTests clangd`, then lit `clang/test/Reflection clang/test/CodeCompletion` and ClangdTests `SemanticHighlighting*`. The new tests PASS. `cxx29-macro-supplied-completion*.cpp` still PASS (completion on failure is unchanged).
- [ ] **Step 5: Flip the examples.**
  - In each example lit test, replace the `FAILROLE-NOT: remark: macro role` pairs with the roles the macro sets before its error, in emission order. Each is a `FAILROLE:` line with file:line:col and kind; take them from the RUN's output and check each against the header's role calls.
  - For the token the error names (`ol` in `html!`, `mtr` in `qty!`, `agee` in `sql!`, `trem` in `grammar!`, ...), the report states whether it gets a role, with the header line that sets it. A role there is right only when the header sets it on purpose before detecting the error (an end tag is a tag), never as a leftover.
  - Keep `--implicit-check-not='remark: macro completion'`, and add `--implicit-check-not='remark: macro role'` so no unexpected role passes.
  - In the five replay scenarios, the before-picture becomes the role's type with no `dependentName`. For example, `semantic-tokens must-contain 5:24:2:class` with `never-contain 5:24:2:unknown`.
  - Rewrite the "(today)" comments to describe the new behaviour.
  - Run `build-llvm/bin/llvm-lit -sv clang/test/Reflection/macro-examples` and the full replay: 0 FAIL.
- [ ] **Step 6: Commit** `[clang] Roles of an expansion that reported located errors are delivered (K2)`.

### Task 3: K11 - recovery expansion `__recover`

**Files:**
- Modify: `libcxx/include/__meta/token_locations.h` (add `__recover` after `__complete`), `libcxx/include/__meta/metafunction_ids.h` (append `__metafn_macro_recover` after `__metafn_macro_complete`)
- Modify: `clang/lib/AST/ExprConstantMeta.cpp`
  - Append the table entry `{ Metafunction::MFRK_bool, 1, 1, macro_recover }` after `macro_complete`; its `ImplFn` is never reached, as for `tokens_join`.
  - Add `Metafunction::isMacroRecover()`, which compares `ImplFn`, as `getTokenArrayOp` does.
- Modify: `clang/include/clang/AST/Metafunction.h`, `clang/lib/AST/ExprConstant.cpp`
  - Add `EvalInfo::MacroRecoveryExpansion` (`std::optional<APValue>` holding a token sequence).
  - Handle `isMacroRecover()` natively next to the token-array ops (it writes `EvalInfo`).
  - `Expr::EvaluateMacroBody` gets `APValue *Recovery = nullptr`, set when the body recorded one.
- Modify: `clang/include/clang/AST/Expr.h`, `clang/include/clang/Sema/Sema.h`, `clang/lib/Sema/SemaExpr.cpp`
  - `EvaluateMacroExpansion(..., bool *Deferred = nullptr, bool *Recovered = nullptr)`; recovery is used only when `Recovered` is non-null.
  - Thread `Recovered` through `EvaluateMacroInvocation`, and pass it from the expression path (`BuildExpressionMacroExpansion`), the declaration path (about line 7742) and the statement path (about line 7858).
- Modify: `clang/docs/LanguageExtensions.rst` (the `__recover` contract next to the `__role` paragraph)
- Test: `clang/test/Reflection/expression-macro-recover.cpp` (new), `libcxx/test/libcxx/meta/token_recover.verify.cpp` (new), ClangdTests `SemanticHighlighting.MacroRecoveryHole`

**Interfaces:**
- Produces `consteval bool mx::__recover(std::meta::token_sequence expansion)`:
  - It records `expansion` as the invocation's recovery expansion; a later call replaces an earlier one.
  - It returns `true` when recorded, which happens in the final evaluation of a macro body.
  - It returns `false` and records nothing outside a macro body or in a speculative evaluation.
- In `EvaluateMacroExpansion`'s located-error branch, when the body returned, a recovery was recorded and the caller passed `Recovered`:
  - the located diagnostics and roles (Task 2) are emitted;
  - `Expansion` is the recovery;
  - `*Recovered = true`, and the function returns `false` (proceed).
- In every other case, the recovery is ignored.
- `BuildExpressionMacroExpansion` keeps the `note_macro_expanded_here` logic and `CheckMacroArgumentEvaluation` on the parsed expression. When `Recovered`, it returns `CreateRecoveryExpr(begin, end, {Parsed}, Parsed->getType())`, or `ExprError()` when that is invalid (`-fno-recovery-ast`, a SFINAE context). The note is added only for errors from parsing the recovery tokens, never because of the wrapper.

- [ ] **Step 1: Write the failing tests.** `expression-macro-recover.cpp` has a `-verify` RUN, an `-Xclang -ast-dump -Xclang -ast-dump-filter=<function>` RUN checked with FileCheck, and a `-Rmacro-role` RUN for the template case. Each case is a small `__macro`.

  Clang already reports nothing more after a failed initializer (probe 2026-12-14), so "no further error" never proves that a recovery was used. Every "used" case has a positive: an undeclared `marker_*` name in the recovery, whose `use of undeclared identifier` error only a parsed recovery can produce, or an AST line. Every "not used" case relies on `-verify`, which fails on the marker's unexpected error.
  1. Expression, used and wrapped: `want3!(a b)` reports `want three tokens`, recovers `^^{ 0 }` and returns `^^{}`.
     - The AST RUN on `use_want3` shows the invocation's expansion as a `RecoveryExpr` of type `int` whose child is `IntegerLiteral ... 0`.
     - `static_assert(want3!(a b) == 1);` gives only the located error. Unwrapped, the recovered `0` would fail it.
  2. Typed and `auto` variables: `str_or!(bad)` recovers `^^{ std::string() }`.
     - The AST RUN shows `std::string s = str_or!(bad);` initialized from a `RecoveryExpr` of type `std::string`.
     - `auto a = str_or!(bad); a.size();` gives only the located error.
  3. A real error inside the recovery: `hole!(bad undeclared_name)` recovers `^^{ ((void)(undeclared_name), 0) }`. Expect the located error and `use of undeclared identifier 'undeclared_name'` with its "expanded here" note (pin the note text from `note_macro_expanded_here`).
  4. No located error: `ok!(1 2 3)` calls `__recover(^^{ 0 })` and returns `^^{ 42 }`. `static_assert(ok!(1 2 3) == 42);` passes.
  5. Hard failure after recording: `__recover(^^{ marker_hard })`, `__error`, then a division by zero. `-verify` expects the located error and the evaluation notes only, with no `marker_hard` error.
  6. `std::constexpr_error_str` only, after `__recover(^^{ marker_str })`. Expect `reported an error` only.
  7. Last call wins: `__recover(^^{ marker_first })`, then `__recover(^^{ ((void)marker_second, 0) })`, then a located error. Expect the `marker_second` error and no `marker_first` error.
  8. Declaration position: `decl_or!(bad);` at namespace scope recovers `^^{ struct recovered_type { int v; }; }`. Then `recovered_type r{1};` compiles; today it is an undeclared identifier.
  9. Statement position: in a function, `stmt_or!(bad);` recovers `^^{ int from_recovery = 0; }`. Then `return from_recovery;` compiles.
  10. A recovery that does not parse: `__recover(^^{ 1 + })`. Expect the located error, `expected expression` and the "expanded here" note.
  11. Outside a macro body: `static_assert(!mx::__recover(^^{ 0 }));`.
  12. Template: a macro that calls `std::meta::expand_at_instantiation()`, reports a located error and recovers `^^{ ((void)marker_tpl, 0) }`, invoked in `template <class T> int tpl(T)`. At `tpl<int>(1)`:
      - the located error and the `marker_tpl` error are reported once, with the instantiation note;
      - the `-Rmacro-role` RUN shows its role.

  `token_recover.verify.cpp` (libc++, `UNSUPPORTED` before c++29) exercises the header API: a macro that reports `mx::__error` and recovers `^^{ ((void)undeclared_in_recovery, 0) }`. Its `expected-error`s are the located error and the undeclared `undeclared_in_recovery`.

  ClangdTests `MacroRecoveryHole`: in `int target = 0; int bad = hole_macro!(oops $h[[target]]);`, the macro reports at `oops` and recovers `^^{ ((void)(\(ts[1])), 0) }`. `target` at `$h` is highlighted `Variable` (today `Unknown`), and the AST's diagnostics are exactly the located error.
- [ ] **Step 2: Run them.** All fail, because `__recover` does not exist.
- [ ] **Step 3: Implement** the Interfaces above.
  - The native handler evaluates its argument, unwraps the one-field `std::meta::token_sequence` struct as `EvaluateMacroBody` does, and stores it.
  - `EvaluateMacroBody` copies `Info.MacroRecoveryExpansion` into `*Recovery` before returning, success or not.
  - Document `__recover` in `LanguageExtensions.rst`:
    - when it is used: a located error, and the body returned;
    - where: expression, declaration and statement invocations;
    - that diagnostics from the recovery are reported normally;
    - that the program stays ill-formed;
    - that an expression result is a recovery expression of the recovery's type.
- [ ] **Step 4: Rebuild and run.**
  - `nice ninja -C build-llvm -j6 clang ClangdTests clangd`, then `nice ninja -C build-libcxx -j6 cxx-test-depends`.
  - lit `clang/test/Reflection clang/test/CodeCompletion clang/test/PCH clang/test/Modules`, ClangdTests `SemanticHighlighting*`, and libc++ `libcxx/test/libcxx/meta libcxx/test/std/experimental/token-injection`.

  All PASS.
- [ ] **Step 5: Fresh-process loop.** `for i in $(seq 25); do build-llvm/bin/llvm-lit -q clang/test/Reflection/expression-macro-recover.cpp || echo FAIL $i; done` prints no FAIL.
- [ ] **Step 6: Commit** `[clang] __recover: a recovery expansion after located errors (K11)`.

### Task 4: Examples adopt the new role kinds

**Files:**
- Modify: `cxx26/examples/macros/include/{sql,json,qty,tex,regex,grammar}.h`
- Test: the six lit tests in `clang/test/Reflection/macro-examples/`, the six replay scenarios `example-{sql,json,qty,tex,regex,grammar}`

**Interfaces:**
- Consumes: Task 1's kinds.
- Produces these roles:

  | Macro | Token | Kind |
  |---|---|---|
  | `sql!` | SQL keywords (today `macro`) | `keyword` |
  | `sql!` | numeric literals | `number` |
  | `sql!` | string literals | `string` |
  | `json!` | `true`, `false`, `null` | `keyword` |
  | `json!` | numbers (a touching leading `-` is included as a two-token range) | `number` |
  | `json!` | string values | `string` |
  | `qty!` | the number of each quantity | `number` |
  | `tex!` | numbers | `number` |
  | `regex!` | the pattern string literal | `regexp` |
  | `grammar!` | each `"literal"` | `string` |
  | `grammar!` | each character class, `[` through `]` as one range | `regexp` |

  Nothing else changes: values, types, diagnostics and completion stay the same.

- [ ] **Step 1: Write the failing tests.**
  - In each lit test, update the ROLE expectations:
    - `sql!` keyword lines change from `kind=18` to `kind=24`;
    - add the new number, string, keyword and regexp lines with file:line:col;
    - the RUN keeps `--implicit-check-not='remark: macro role'`.
  - In each replay `expect`, add `must-contain` lines for the new types at positions in its `t.cpp`: a `sql!` keyword as `keyword`, a `json!` `true` as `keyword` and a number as `number`, a `regex!` pattern as `regexp`, a `qty!`/`tex!` number as `number`, a `grammar!` literal as `string` and a class as `regexp`.
  - Pair each with `never-contain` of the old kind at the same position, for example `...:macro` for a `sql!` keyword.
- [ ] **Step 2: Run them.** They fail with the old kinds.
- [ ] **Step 3: Implement** the role changes in the six headers.
- [ ] **Step 4: Run** the six lit tests and the libc++ example tests for these six (`libcxx/test/std/experimental/token-injection/examples/{sql,json,qty,tex,regex,grammar}.pass.cpp`), which pass unchanged. Then run the full replay (0 FAIL) and the examples build with ctest (13/13).
- [ ] **Step 5: Commit** `[examples] Keywords, numbers, strings and patterns get their own role kinds`.

### Task 5: Recovery for the expression examples (`html!`, `json!`, `tex!`)

**Files:**
- Modify: `cxx26/examples/macros/include/{html,json,tex}.h`
- Test: `clang/test/Reflection/macro-examples/{html,json,tex}.cpp`, `json-pch.cpp`; replay `example-{html,json,tex}`

**Interfaces:**
- Consumes: Task 3's `mx::__recover`.
- Produces: on a located error (never while completing), each macro recovers:

  | Macro | Recovery expansion |
  |---|---|
  | `html!` | `((void)(<hole 1>), ..., (void)(<hole n>), std::string())`, holes in source order, each once; with no holes, `std::string()` |
  | `json!` | `((void)(<value 1>), ..., (void)(<value n>), 0)`: every value expression of the input, nested objects and arrays included, each once, in source order |
  | `tex!` | `((void)(<var 1>), ..., 0.0)`, every variable token of the input once, in source order |

  No example code calls `__recover` on a path without an error.

- [ ] **Step 1: Write the failing tests.** Today clang already stays quiet after these invocations fail (see Deviations), so each test proves that the C++ inside was parsed:
  - `html.cpp`: `std::string s = html!(<ul class="a">{ cnt }</ol>);` with `cnt` undeclared reports the end-tag error and `use of undeclared identifier 'cnt'` at the hole.
  - `json.cpp`: `auto cfg = json!({"a": 1, "a": prot});` with `prot` undeclared reports the duplicate-key error and `use of undeclared identifier 'prot'`.
  - `tex.cpp`: `double y = tex!(q + \fr{1}{2});` with `q` undeclared reports the unknown command and `use of undeclared identifier 'q'`.
  - `json-pch.cpp`: the `json.cpp` case with `json.h` from the PCH gives the same two errors, and in a `-Rmacro-role` RUN the same roles as without the PCH.
  - Each file keeps its other CASE_FAIL rows unchanged. `-verify` proves nothing else is reported.
  - Replay `example-html`: in the broken invocation of `t.cpp`, a hole naming a declared variable is `must-contain ...:variable`, paired with `never-contain ...:unknown` at the same position. If `t.cpp` has no broken invocation with a hole, add one at the end of the file, so earlier positions do not move.
- [ ] **Step 2: Run them.** They fail: today the C++ inside a failed invocation is never parsed, so the undeclared-name errors are missing and the replay hole is `unknown`.
- [ ] **Step 3: Implement** the three recoveries.
- [ ] **Step 4: Run** the three lit tests and `json-pch.cpp`, the libc++ example tests `{html,json,tex}.pass.cpp` (unchanged and passing), the full replay (0 FAIL), and the examples build with ctest.
- [ ] **Step 5: Commit** `[examples] html!, json! and tex! supply a recovery expansion`.

### Task 6: Recovery for the declaration examples (`bitflags!`, `grammar!`, `args!`)

**Files:**
- Modify: `cxx26/examples/macros/include/{bitflags,grammar,args}.h`
- Test: `clang/test/Reflection/macro-examples/{bitflags,grammar,args}.cpp`, `cxx26/examples/macros/test/args_test.cpp` (unchanged, must pass); replay `example-{bitflags,grammar,args}`

**Interfaces:**
- Consumes: Task 3's `mx::__recover`.
- Produces: on a located error (never while completing), each macro recovers the declarations it would produce from the entries without errors:

  | Macro | Recovery |
  |---|---|
  | `bitflags!` | the full type (constants, operators, formatter); a duplicate flag keeps its first occurrence; a flag with another located error is dropped |
  | `grammar!` | a struct and a `parse_<rule>` for every rule defined in the invocation (a duplicate keeps its first definition). A reference to an undefined rule becomes a member of type `std::monostate`. The body of a rule affected by an error may be `return std::nullopt;`, since the program is ill-formed and never runs. No new names beyond those of a valid expansion |
  | `args!` | the options struct, `parse` and `help`; a duplicate flag keeps its first occurrence; an entry missing its help string uses `""`; a malformed entry is dropped |

  A value that does not fit the underlying type of `bitflags!` stays a `static_assert` failure from the injected code, which is not a located error, so no recovery is involved.

- [ ] **Step 1: Write the failing tests:**
  - `bitflags.cpp`: `bitflags!(t : std::uint8_t { read = 1, read = 2 }); static_assert(t::read.bits() == 1);` reports only the duplicate-flag error.
  - `grammar.cpp`: `grammar!(calc { expr = trem; term = "x"; }); calc::term t; auto r = calc::parse_term("x");` reports only the undefined-rule error.
  - `args.cpp`: the duplicate-flag case (today five errors on two lines) reports only the duplicate-flag error, and a later `options o; o.verbose;` compiles.
  - Delete the cascade `expected-error` lines that these replace (today's before-pictures).
  - Replay `example-grammar` (and `example-args` if its `t.cpp` has a failing invocation): `diagnostics never-contain use of undeclared identifier 'calc'` paired with the located error's `must-contain`.
- [ ] **Step 2: Run them.** They fail with today's cascades.
- [ ] **Step 3: Implement** the three recoveries.
- [ ] **Step 4: Run** the three lit tests, the libc++ example tests `{bitflags,grammar}.pass.cpp`, and the examples build with ctest (`args_test` included). All pass unchanged. Then run the full replay: 0 FAIL.
- [ ] **Step 5: Commit** `[examples] bitflags!, grammar! and args! supply a recovery expansion`.

### Task 7: Docs, gate, editor check, cost, close

**Files:**
- Modify: `clang/docs/LanguageExtensions.rst` (the six kinds with their values; the K2 delivery rule), `libcxx/include/__meta/token_locations.h` (comments only, if the docs pass shows a gap), `cxx26/examples/macros/README.md`

- [ ] **Step 1: Docs.**
  - In `LanguageExtensions.rst`: the role kind list with 23-28; roles of an expansion that reported located errors are delivered when the body returned; the `__recover` paragraph (Task 3) checked against the final behaviour.
  - In the README:
    - remove the K1, K2 and K11 limit lines, and the "roles lost" / "one error removes" items of the table's limits column;
    - add what remains: `sql!`, `format!`, `tr!` arguments unparsed on an error; no `decorator`/`event` user;
    - update the K→issue sentence.
- [ ] **Step 2: Gate,** on the last commit, in this order, stopping at the first failure:
  1. `nice ninja -C build-llvm -j6`
  2. `nice ninja -C build-llvm -j6 clang-test-depends ClangUnitTests ClangdTests`
  3. `cxx26/dev/testrun.sh check-clang`
  4. ClangdTests (all)
  5. clangd lit
  6. libc++ `libcxx/test/std/experimental/token-injection libcxx/test/libcxx/meta` at `std=c++29`, cache wiped
  7. the full replay
  8. `ninja -C build-examples -t clean`, then the examples build with ctest

  Record each step's result for the closing comment.
- [ ] **Step 3: Vocabulary audit.**
  - Assemble an include dir from `libcxx/include` plus `__config_site` and `__assertion_handler` from `build-libcxx/include/c++/v1`.
  - Clone the draft at tag `n5050` with `--depth 1` into scratch.
  - Run `python3 -I libcxx/utils/vocabulary_audit.py --draft <draft> --sd6 libcxx/utils/sd6_lib_macros.txt --allow libcxx/utils/vocabulary_allowlist.txt --clang build-llvm/bin/clang++ --include <dir>`.

  The expected result is `0 unexplained entries`. If `__recover` or an enumerator is listed, add an allow-list line citing #558.
- [ ] **Step 4: Neovim check.** For each file, run `cxx26/dev/nvim-check/run.sh <t.cpp> <out>` and grep the output:
  - `scenarios/example-sql/t.cpp`: a keyword is `keyword`, and the failing invocation's table and column tokens have their roles, not `unknown`;
  - `example-json/t.cpp`: `true` is `keyword`, a number is `number`;
  - `example-regex/t.cpp`: the pattern is `regexp`;
  - `example-html/t.cpp`: `5:24:2:class`, and the hole of the broken invocation is `variable`;
  - `example-grammar/t.cpp`: no `DIAG` with `undeclared identifier 'calc'` (or the scenario's equivalent).

  Each must match. The `LEGEND` line ends with `comment,string,keyword,number,regexp,decorator,event`.
- [ ] **Step 5: Cost.**
  - Run `cxx26/dev/macro-examples/measure-clangd.sh` for the nine changed examples.
  - Compare with slice 0's table (#564 closing comment).
  - A delta that grew by more than 1 s gets a performance issue before the close. `sql!`'s +148 s is #571, already known.
- [ ] **Step 6: Prune** `Output/` under `build-llvm/tools/clang/test` and `build-libcxx/libcxx/test`.
- [ ] **Step 7: Close.**
  - Ask the advisor to validate.
  - Push `cxx29`, then confirm with `git ls-remote` that the remote branch equals HEAD.
  - Then, chained with `&&`:
    - tick the #558 checklist;
    - comment with the gate table, the Neovim results and the cost table, noting that K2's "references" arrive with K3 in #559;
    - close #558;
    - tick slice 1 on epic #565.
