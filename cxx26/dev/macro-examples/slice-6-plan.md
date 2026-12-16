# Macro example suite, slice 6 (papers) - Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rewrite the two draft papers in `cxx26/papers/` around the eleven example macros. Every code block a paper quotes is a marked region of a file the fork compiles, and a lit test fails when the quote and the source differ. The papers gain the facilities of slices 1-5, the revised recommended practice, the enum-stability position, and implementation-experience numbers re-gathered on one named commit with the commands that reproduce them. Then close #563 and the epic #565.

**Architecture:**
- **Quotes are regions, not copies.** A paper's `<pre><code>` block names its source (`data-src="<repo path>#<region>"`). The source marks the region with two comment lines. `cxx26/papers/paper_code.py` extracts the region, compares it with the block, and compiles the source with the fork.
- **Outputs are re-run, not copied.** A diagnostic, remark or completion output block (`data-out`) is the fork's output for a small file in `cxx26/papers/examples/`, normalized for paths. The checker re-runs the compiler and compares.
- **Prose code is checked too.** Inline `<code>` that holds fork code (an invocation, a quote, a remark) must be a substring of a checked block; a fork `__x` name must be declared in `<__meta/token_locations.h>`.
- **Numbers live in one JSON file.** `cxx26/papers/numbers.json` holds every measured value, the commit it was measured on and the exact commands. Paper text shows values through `<span data-num="key">` and commands through a `data-commands` block; a permanent lit RUN compares them with the JSON.
- **One lit test runs the checker** (`clang/test/Reflection/macro-examples/paper-code.test`). It runs in every later lit run of the `macro-examples` dir and in check-clang, so a header change that breaks a quote fails at once.
- No compiler, clangd or libc++ change. A paper claim the fork does not support is a finding: file it, do not build it.

**Tech Stack:** HTML (the papers' existing style), Python 3 standard library (`html.parser`, `json`, `subprocess`), bash, clang lit, the fork's `build-llvm/bin/clang++` and `clangd`, `-ftime-trace`, `cxx26/dev/macro-examples/measure-clangd.sh`, `cxx26/dev/clangd-stress/lsp_probe.py`, the replay harness.

**Spec:** `cxx26/dev/macro-examples/macro-examples-design.md`, sections "Slices" (slice 6), "Completion while typing", "API additions" (the last sentence: K5/K6/K8 to the located-diagnostics paper, K1-K4/K7/K9/K10 to the editor paper), "Anti-goals" (enum renumbering, wrong information), "Gaps found while designing" (G1), "Evidence per slice" (cost bar). The earlier plans (`slice-1-plan.md` to `slice-5-plan.md`, `gaps-plan.md`) define what this slice describes; their closing comments on #558-#562 and #594 supersede them.

**Issues:** #563 (this plan), epic #565, the gaps-plan issue #594. Folded gaps: none; #573's derived-name question is handed to this slice by the gaps plan (ruling R9) and lands as an open question (Task 5). A finding goes to a new issue (`-R spwn02/clang-cxx26`, label `cxx29`) and is linked from #563.

Execution: subagent-driven (owner's choice for slice 1)

## Global Constraints

- **Scratch.** `T` = the executor's job scratch directory (never inside the repo). Scratch files, probes and logs go under `$T/...`.
- **No code changes in the compiler, clangd or libc++.** Allowed: the papers, `cxx26/papers/**`, `cxx26/dev/macro-examples/*` scripts, region-marker comment lines in example sources, replay `expect` re-pins that marker lines force, the new lit tests and their inputs, `cxx26/examples/macros/README.md`. If a task finds it needs anything else, stop and report.
- **Papers stay unpublished drafts.**
  - Document number stays `DXXXX`. The revision changes explicitly from R0 to R1 in three places per paper: `<title>DXXXX R1: ...</title>`, the header `Document #: DXXXX R1`, and the revision history. Date is the day Task 6 fills the numbers.
  - The Reply-to `<p>` text equals `Reply-to: [AUTHOR NAME, AFFILIATION, EMAIL]` exactly, once per paper. No `mailto:`, no e-mail address, no `<meta name="author">`.
  - References cite repo-relative paths only, never the repository URL (it carries the owner's account name).
  - The proposed standard API keeps non-reserved names; fork `std::meta::__x::__name` spellings appear only in fork examples and "Implementation experience".
- **Private names.** They never appear in this plan or in any committed file.
  - The deny-list is `cxx26/papers/.private-names` (one name per line, git-ignored through a committed `cxx26/papers/.gitignore` line `.private-names`). Task 1 writes it from the owner's standing rules in the executor's session memory.
  - `paper_code.py` reads it on every `check` and `scan`, and fails with `cxx26/papers/.private-names is missing: write it (Task 1) before checking` when it is absent. It never skips.
  - Scope: both papers, `cxx26/papers/examples/**`, `cxx26/papers/numbers.json`, and the text of every issue comment this slice posts (drafted to a file outside the tree and run through `paper_code.py scan <file>` before `gh issue comment --body-file`).
  - In lit, the deny-list path is a checker option (`--deny <file>`): the lit RUNs pass a fixture list holding a synthetic name (`Zyxqv`), so the committed test never depends on the private file. The executor's `check` runs use the default path.
- **Every fork-spelling code block is a region** of a file under one of these prefixes (any other `data-src` path fails `data-src path not allowed`):
  - `cxx26/examples/macros/demo/` (valid uses; built and run by the examples build);
  - `cxx26/examples/macros/include/macro_examples/` (implementation excerpts; path after the gaps plan's header move);
  - `cxx26/papers/examples/` (new: small TUs that invoke an example to show an output; also the fork's value tables, `kinds.cpp`);
  - `clang/test/Reflection/macro-examples/Inputs/paper-code/` (lit fixtures only).
  - No toy macro survives in either paper. A `.h` region counts only if that header appears in the `-MD -MF` dependency output of at least one TU the same `check` run compiles (else `<header>: quoted but included by no compiled source`).
- **`data-wording` blocks** hold proposed standard declarations only. The checker fails one that contains `__`, `std::meta::__x`, `!(` or `^^{` (`data-wording block contains fork code`).
- **Region markers** (exact):
  - begin: a line whose only content is `// paper: begin <region>`; end: `// paper: end <region>`; `<region>` matches `[a-z0-9-]+` and is unique per file.
  - The extracted text is the lines strictly between the markers, nested marker lines removed, then the common leading indentation removed, then a single trailing newline removed.
  - A marker that starts inside a string, character or raw-string literal, inside a block comment, or right after a line ending in `\` fails (`<file>:<line>: marker inside a literal or continuation`). The checker uses a small scanner for literals and comments.
  - Markers are comments and change no behaviour, but they shift header line numbers. All markers both papers need are added in one commit (Task 4 Step 3); any later marker re-runs `update --outputs` on both papers and reads the diff.
- **Block kinds** (every `<pre><code>` carries exactly one; a checked `<code>` holds text only, no child element: `block <i>: child element inside a checked block`):

  | Attribute | Content | Checked by `check` |
  |---|---|---|
  | `data-src="path#region"` | the region text, HTML-escaped | text equality; `.cpp` sources compile with no diagnostics unless they are `data-out` sources; `.h` sources through the dependency rule |
  | `data-out="path"`, `data-exit="0\|1"`, optional `data-flags`, `data-grep` | the normalized output | re-run, exit status equality, text equality, non-empty |
  | `data-commands` | the commands that produced `numbers.json`, or `pending` before Task 6 | non-empty only; `numbers --check` compares it |
  | `data-wording` | proposed standard declarations | the fork-code ban above |

- **Compile recipe**, run with the repository root as working directory:
  `<clang++> -std=c++29 -nostdinc++ -isystem libcxx/include -idirafter build-libcxx/include/c++/v1 -I cxx26/examples/macros/include -I clang/test/Reflection/macro-examples/Inputs/lyra-stub -fsyntax-only -fno-color-diagnostics <data-flags> <repo-relative file>`.
  - `%s` in `data-flags` expands to the repo-relative source path (for `-Xclang -code-completion-at=%s:L:C`).
  - The output is the stderr text, then, if stdout is non-empty, a line `--- stdout ---` and the stdout text. Both are decoded as UTF-8 (`errors="strict"`; `tex!` prints `√`), independent of the locale.
  - Normalization, in order: the absolute repository root plus `/` is removed; **the repo-relative directory of the source being compiled plus `/` is removed** (fixtures and paper examples alike print `name.cpp:L:C`); the prefix `cxx26/examples/macros/include/` is removed; trailing whitespace is stripped per line; with `data-grep="a || b"` only lines containing one of the substrings are kept.
  - An exit status other than `data-exit`, or a signal, fails the block (`compiler exit <code>, expected <data-exit>` / `compiler crashed`). An empty normalized output fails (`empty output`).
  - Compiles are cached by `(path, data-flags)`; the same file with other flags runs again.
  - A mismatch message ends with `(run 'paper_code.py update --outputs' and read the diff)`.
  - Prefer a `data-grep` that keeps only lines of the user's file where the claim allows it, so a header edit above a note does not fail check-clang.
- **Inline code.** Every inline `<code>` (prose and table cells) is classified:
  - a single name, qualified name, path or issue reference (`^[A-Za-z_#~][A-Za-z0-9_:./<>#~-]*$`) is exempt, except that a name containing `__` other than in `std::meta::__x` itself must be declared in `libcxx/include/__meta/token_locations.h` (`inline code '<text>' names no fork facility`);
  - anything else that contains `!(`, `!<`, `^^`, `__` or `remark:` must be a substring of a checked block's text in the same paper, after collapsing whitespace (`inline code '<text>' is not in a checked block`);
  - other inline code (`-Rmacro-record`, `1 << 2`) is free.
- **Numbers.**
  - Measured on one commit **M**: HEAD after every change outside the post-M allowlist (end of Task 5). `numbers.json` names it in `"measured_commit"`.
  - **Post-M allowlist** (cannot change a measured value): `cxx26/papers/**` (papers, `numbers.json`, `paper_code.py`, `examples/`, `.gitignore`), `clang/test/Reflection/macro-examples/paper-*.test`, `clang/test/Reflection/macro-examples/Inputs/paper-code/**`, example-source diffs that are only `// paper:` lines, and `cxx26/dev/clangd-replay/scenarios/*/expect` lines whose removed and added versions are equal after replacing every digit run with `N` (marker re-pins). `numbers --check` enforces it. Anything else reruns Task 6 on a new M.
  - Executors do not commit ticked plan checkboxes after M.
  - Integers print with `,` thousands separators at 10,000 and above (`46,178`), otherwise plain; milliseconds are integers; strings print as is.
  - In each paper's `section#experience`, a number of 3 or more digits outside a `data-num` span fails (`unchecked number '<n>' in section 4`). The revision history is exempt.
- **Absolute paths.** `check` and `scan` fail on `/home/`, `/Users/` or a drive path (Python pattern `r"/home/|/Users/|[A-Za-z]:\\"`), in the papers, `cxx26/papers/examples/**` and `numbers.json`; every `numbers.json` command is repo-relative.
- **Cost bar (spec):** every large input fits under the default `-fconstexpr-steps` (1048576); a clangd delta over 1 s has an issue (open or closed), and the paper states its cause in one sentence.
- **Builds and disk.** No compiler build is expected. If the gate needs one: `nice ninja -C build-llvm -j6` at most, `-j4` when `free -g` shows under 16 GiB available; never start a build while a lit run, a measurement or the stress run uses the binaries; wipe `build-libcxx/libcxx/test/__config_cache__` before every libc++ lit run; prune `Output/` after the gate; `df -h .` before a full build.
- **Logs live outside the tracked tree:** every gate, replay, measurement and stress log goes to `.superpowers/sdd/slice-6/logs/` (ignored by `.superpowers/sdd/.gitignore`).
- **Measurements run alone.** One `measure-*.sh` or stress run at a time, with no build, lit run or Neovim harness running.
- **Background jobs:** `run_in_background`, wait on the PID (`while kill -0 $PID`) or a `DONE` marker; never `pgrep -f`/`pkill -f`; zsh does not word-split `$VAR`, so loops go in bash scripts.
- **Lit scope.** A task that touches an example source or `cxx26/papers/` runs the whole `clang/test/Reflection/macro-examples` dir. `paper-code.test` costs about 31 compiles (about 70 CPU-s, about 18 s wall at `--jobs 4`, measured 2026-12-16 at 1.2-2.8 s per demo).
- **Replay evidence:** `grep -c '^done '` equals `ls -d cxx26/dev/clangd-replay/scenarios/*/ | wc -l`, and `grep FAIL` is empty.
- **Tests.** Red first. Exact expected values (checker messages, compiler output, numbers). No `CHECK-NOT` without a positive check on the same RUN. No refusal test flipped to success. Every negative fixture carries the placeholder author line and the `DXXXX R1` title, so it fails for its own reason only.
- **Commits.** One per task unless the task lists several. Styles `[docs] ...` (papers, checker, lit tests), `[examples] ...` (markers, scripts under `cxx26/dev/macro-examples/`). No `Co-Authored-By` or Claude trailers (owner rule). No push before Task 7's advisor validation.
- **GitHub.** Always `gh ... -R spwn02/clang-cxx26`. Comments go through `scan` first. #563 and #565 close only after advisor validation (Task 7).
- **Commands used throughout:**
  - clang lit: `build-llvm/bin/llvm-lit -sv <paths>`
  - checker: `python3 -I cxx26/papers/paper_code.py check --clang build-llvm/bin/clang++ --repo . cxx26/papers/*.html`
  - libc++: `rm -rf build-libcxx/libcxx/test/__config_cache__ && libcxx/utils/libcxx-lit build-libcxx -sv --param std=c++29 <paths>`
  - ClangdTests, one test: `build-llvm/tools/clang/tools/extra/clangd/unittests/ClangdTests --gtest_filter=<Suite.Test>`
  - clangd lit: `build-llvm/bin/llvm-lit -sv clang-tools-extra/clangd/test`
  - replay: `bash cxx26/dev/clangd-replay/run-all.sh "$PWD/build-llvm/bin/clangd" > .superpowers/sdd/slice-6/logs/replay.log 2>&1`, then the two greps
  - examples build: `nice ninja -C build-examples -j6 && ctest --test-dir build-examples --output-on-failure`
  - Neovim: `cxx26/dev/nvim-check/run.sh FILE OUT`
  - probe flags: `-std=c++29 -nostdinc++ -isystem libcxx/include -idirafter build-libcxx/include/c++/v1 -I cxx26/examples/macros/include -fsyntax-only`

## Deviations from the design

- **K11's placement (paper author's call; ruling).** K11 goes into the located-diagnostics paper, as section "After a located error: the recovery expansion". R0 of that paper specifies that a located error discards the returned tokens, and K11 is the exception to exactly that rule; its behaviour (diagnostics from the recovery are reported normally, the program stays ill-formed) is diagnostic semantics. The editor paper cross-references it in one paragraph that states the editor rule: the recovery's own C++ (holes, declarations) produces ordinary C++ editor information, and the macro's records follow the K2 delivery rule unchanged. It quotes no K11 code. Cost if wrong: one section moves between papers.
- **K2 is stated in both papers.** Its rule (records of an expansion that failed only by located errors are delivered) is editor practice and goes in the editor paper's recommended practice; the located-diagnostics paper states the evaluation side in one sentence (the body's returned tokens are still read for records and recovery).
- **Enum-stability position (ruling).** The editor paper proposes:
  - the standard names the role kinds and role modifiers (the modifier type stays a bitmask type, as R0 has it) and the completion kinds, listing each kind by its own name with a one-line meaning; the wording does not cite LSP;
  - their values are unspecified (precedent: `memory_order`); code portable across implementations uses the names;
  - an implementation may provide further kinds and modifiers beyond the standard names; there is no reserved value range, because the standard fixes no values for a range to protect, and a vendor kind is told apart by its name;
  - a note (not normative practice, which cannot speak of versions) says implementations are expected to keep a value stable once used.
  - The argument from serialized transports and editor legends (the fork appended kinds 23-28 without moving 0-22, and clangd appended legend entries 25-30 after its 25 existing ones) moves to "Implementation experience". The R0 open question becomes "should the standard also fix the values?". Cost if wrong: one wording paragraph and one poll change.
- **Proposed names for the new facilities (ruling, illustrative):** `token_slice(token, size_t, size_t)` (K5), `located_identifier(token)` (K6), `report_note(info, string_view)` (K8), `recovery_expansion(token_sequence)` (K11), `editor_reference(token[, token], info, bool rename_through = false)` (K3), `editor_link(token use, token def)` (K4), `editor_hover(token[, token], string_view)` (K9), `editor_completion(..., bool snippet = false)` (K10), `completion_offset(token)` (K7, implemented branch only). The papers say they are illustrative, as R0 does, and list naming as an open question.
- **Compile cost is absolute, not a delta (ruling, controller C2).** The stripped-invocation copy does not compile for 10 of 11 large inputs (review probe), so a with/without compile delta would publish a misleading number. `measure-compile.sh` reports the absolute `-fsyntax-only` time per example and the macro share from `-ftime-trace` (Task 3 defines the event rule). The clangd table keeps `measure-clangd.sh` unchanged, as earlier slices published it.
- **Gate counts are entered by hand** into `numbers.json` from Task 6's gate logs; the log file names go beside them, and the reviewer checks them.
- **Claims tables are not committed.** `.superpowers/sdd/slice-6/claims-<paper>.md` (git-ignored) is review material; its summary goes into the #563 closing comment. The durable evidence is the checked blocks and the tests each paper cites in References.
- **The R0 gate and stress numbers are replaced.** Both experience sections get Task 6's numbers; R0's figures move to the revision history as "R0 reported ...".
- **Gaps-plan items with no paper consequence:** #574, #578 and #583 (P4380 rules the fork follows unchanged), #571 and #577 (cost fixes; only their effect on the numbers is visible). #585 gets one sentence in the located-diagnostics paper's §4 (raw arguments draw no `-Wunicode`; positions lexed earlier keep it).

OWNER QUESTION: none. (The K7 and K5/K6 branches are decided by slices 4 and 5; this plan writes both branches.)

## Review Focus

1. **A later header edit inside a quoted region** (any future fix). The lit run of `macro-examples` must fail naming the paper, the block and the first differing line, never pass with a stale quote. Test: Task 2 `DRIFT` RUN.
2. **Code that contains HTML-special characters** (`html!` markup `<ul class="a">`, `regex!` `\k<year>` and `R"(...)"`, `&&`). Extraction, escaping and comparison must round-trip: `update` then `check` passes. Test: Task 2 `ESCAPE` RUN.
3. **Output that depends on where the checker runs** (absolute paths, the build directory, the cwd, the locale). The same paper must check from the repository root and from lit's `Output/` directory, under `LC_ALL=C`. Test: Task 2 `ELSEWHERE` RUN.
4. **Numbers that no longer describe the code.** A non-allowlisted commit after M must make `numbers --check` fail; a marker-only change, a digit-only `expect` re-pin and a checker fix must not. Test: Task 3 `paper-numbers.test`.
5. **A paper sentence that states the wrong branch** (K7 implemented vs documented limit; K5/K6 candidate vs fallback for `tex!`'s `4qc`). Each branch sentence is backed by a `data-out` block from an example that shows the behaviour in either branch, so a wrong branch fails the checker. Test: Task 4 `tex-letter.cpp`, Task 5 `format-complete.cpp`.

---

## File structure

```
cxx26/papers/paper_code.py                                      NEW: check / update / scan / numbers (Tasks 2, 3)
cxx26/papers/.gitignore                                         NEW: ".private-names" (Task 1)
cxx26/papers/.private-names                                     git-ignored deny-list (Task 1, never committed)
cxx26/papers/numbers.json                                       NEW: measured values + commands (Task 6)
cxx26/papers/examples/*.cpp                                     NEW: data-out sources, kinds.cpp (Tasks 4, 5)
cxx26/papers/dXXXX-located-diagnostics-for-token-sequence-macros.html        rewritten (Task 4, numbers Task 6)
cxx26/papers/dXXXX-editor-roles-and-completion-for-token-sequence-macros.html rewritten (Task 5, numbers Task 6)
clang/test/Reflection/macro-examples/paper-code.test            NEW (Task 2; PAPERS RUN Tasks 4-5; numbers RUN Task 6)
clang/test/Reflection/macro-examples/paper-numbers.test         NEW (Task 3)
clang/test/Reflection/macro-examples/Inputs/paper-code/         NEW fixtures (Tasks 2, 3)
cxx26/dev/macro-examples/measure-compile.sh                     NEW (Task 3)
cxx26/dev/macro-examples/measure-steps.sh                       NEW (Task 3)
cxx26/dev/macro-examples/paper-numbers.sh                       NEW: runs all measurements, writes numbers.json (Task 3)
cxx26/examples/macros/demo/*.cpp, include/macro_examples/*.h    region markers only (Task 4)
cxx26/examples/macros/README.md                                 "Papers" paragraph (Task 5)
```

---

### Task 1: Drift check, the reconciliation table, the deny-list

**Files:**
- Modify: `cxx26/dev/macro-examples/slice-6-plan.md` (amendments only).
- Create: `cxx26/papers/.gitignore` (one line `.private-names`); `cxx26/papers/.private-names` (not committed); `.superpowers/sdd/slice-6/landed.md` (git-ignored).

**Interfaces:**
- Consumes, as the earlier plans wrote them (check each against what landed):

  | From | Name or fact | Paper consequence |
  |---|---|---|
  | slice 1 (#558) | role kinds `string 23 ... event 28`; legend indices 25-30 after `comment`; K2 delivery after located errors when the body returned; `consteval bool __recover(token_sequence)`; expression recoveries are do-expressions; member/operator/mem-init/deferred invocations do not recover | editor §2.1, §2.2, §2.11; located §2.7 |
  | slice 2 (#559) | `consteval bool __refers_to(token, info, bool __rename_through = false)` and the two-token form; `consteval bool __note(info, string_view)`; `consteval bool __hover(token, string_view)` and the two-token form; `__complete(..., bool __snippet = false)`; group `MacroRecord` (`-Rmacro-record`); remarks `macro invocation status=%0 expansion=%1 truncated=%2`, `macro reference entity=%q0 rename=%1 expansion=%2`, `macro hover text=%0 expansion=%1`, completion `... snippet=%5`; statuses 0-3; caps 4096 references, 1024 hovers (4096 bytes each, 256 KiB total); clangd `MacroRecordTable`; precedence; rename rule and `macroRenameError`; the R7 answer on `sql!` tables | editor §2.3, §2.5, §2.6, §2.9, §2.10, §4; located §2.6 |
  | slice 3 (#560) | `consteval bool __link(token __use, token __def)`; `macro link expansion=%0` with use, then definition ranges; cap 4096; K4 drives definition, document highlight and rename only; replay `rename-tag-pair` (4:20, 2 edits) added beside slice 2's unchanged `rename-tag` refusal at `br` (4:70) | editor §2.4 |
  | slice 4 (#561) | `consteval token __slice(token, size_t, size_t)`; `consteval token __id(token)`; the spike decision (candidate or fallback) and M3's note choice; rename inside strings edits, inside other tokens refuses; `macro_kit::decode_string`/`value_slice`/`located_id` | located §2.4, §2.5; editor §2.10 |
  | slice 5 (#562) | K7 decision (implemented or documented limit); if implemented, `consteval std::size_t __completion_offset(token)`, the minted token, `format!` placeholder completion; the limit's facts table otherwise; #569 and #572 outcomes | editor §2.8 |
  | #594 | header path `include/macro_examples/`; G1 for member calls (#581) and the operator-macro error; #585 `-Wunicode` silence and its limit positions | editor §2.12; located §4 (#585 sentence) |
  | #594, #573 (ruling R9) | documented limit, option (a): no derived-name API; renaming a `grammar!` rule leaves `parse_<rule>` callers; renaming a generated name is refused with `the name was generated by an expression macro`; `args!` dashed members stay unlinked to their flags; replay pins `example-args` `rename-dry-run` and the `example-grammar` `parse_term` refusal step; "a new API linking a made name to its source tokens is left to the papers slice" | editor §2.10 sentence and §5 open question |
  | #594 | #574, #578, #583, #571, #577 | no paper consequence (Deviations), except the numbers |
  | any | a `TimeTraceScope` in `Expr::EvaluateMacroBody` or `Sema::EvaluateMacroExpansion` (none on bb61f4ab6df6) | Task 3's macro-share rule |

- Produces: `landed.md`, one row per consumed item: `planned | landed (commit, file, exact text) | paper consequence`. Tasks 4 and 5 read it instead of the plans.

- [ ] **Step 1: Read what landed.** For each of #558, #559, #560, #561, #562 and #594: `gh -R spwn02/clang-cxx26 issue view <n> --comments`. Every one must be closed; if one is open, stop and report (this slice runs last).
- [ ] **Step 2: Check the code.**
  - `grep -n 'consteval' libcxx/include/__meta/token_locations.h` lists every `std::meta::__x` facility with its exact signature; copy them into `landed.md`.
  - `grep -n 'remark_macro_' clang/include/clang/Basic/DiagnosticSemaKinds.td` gives the remark texts; `grep -n 'MacroRecord\|MacroRole' clang/include/clang/Basic/DiagnosticGroups.td` the groups.
  - `grep -n 'enum class __semantic_token_kind' -A40 libcxx/include/__meta/token_locations.h` gives the kind values, and the same for the modifier and completion enums; `grep -n 'LastKind' clang-tools-extra/clangd/SemanticHighlighting.h` the legend end.
  - `ls cxx26/examples/macros/include` prints only `macro_examples`.
  - `grep -n 'TimeTraceScope' clang/lib/AST/ExprConstant.cpp clang/lib/Sema/SemaExpr.cpp` around `EvaluateMacroBody` / `EvaluateMacroExpansion`: record the event name, or "none".
  - `git log -1 --format=%H` goes into `landed.md`.
- [ ] **Step 3: Branch facts.** Record, with the comment URL that decided each:
  - **K5/K6:** candidate or fallback.
  - **K7:** implemented or documented limit, and the limit's facts table (what a raw and a plain literal deliver in a completion run).
  - **#577:** fixed, or parked (the papers then cite the `grammar!` cost with its cause).
- [ ] **Step 4: Deny-list.** Write `cxx26/papers/.private-names` from the owner's standing rules in the session memory (the private project names; one per line). Add `cxx26/papers/.gitignore`; `git check-ignore -v cxx26/papers/.private-names` prints that rule; `git status --porcelain` does not list the deny-list.
- [ ] **Step 5: Amend.** Every difference changes this plan's Tasks 4-5 text; write each as `Amendment: <what> - <landed evidence>` at the end of this task and as one `scan`ned comment on #563. A missing facility the papers need stops the slice: file it, link it from #563, report.
- [ ] **Step 6: Commit** `cxx26/papers/.gitignore` and the amendments: `[docs] Slice 6: drift check amendments; papers deny-list is ignored`.

### Task 2: The paper-code checker and its lit test

**Files:**
- Create: `cxx26/papers/paper_code.py`, `clang/test/Reflection/macro-examples/paper-code.test`, `clang/test/Reflection/macro-examples/Inputs/paper-code/{deny.txt,src.cpp,src.h,orphan.h,escape.cpp,out.cpp,marker-bad.cpp,good.html,drift.html,unmarked.html,noregion.html,badpath.html,orphan.html,wording-fork.html,child.html,escape.html,escape-blank.html,out-good.html,out-drift.html,out-exit.html,out-empty.html,out-stdout.html,inline.html,number.html,author.html,title.html,private.html,abspath.html,marker-bad.html}`.

**Interfaces:**
- Produces (`paper_code.py`, standard library only, `#!/usr/bin/env python3`):
  - `check --clang <clang++> --repo <root> [--deny <file>] [--jobs N] PAPER...`: exit 0 when everything passes, else exit 1 after printing every failure, one per line. Default `--deny` is `<root>/cxx26/papers/.private-names`; default `--jobs 4`.
  - `update --repo <root> [--clang <clang++> --outputs] PAPER...`: rewrites the text of every `data-src` block from its region (`html.escape(text, quote=False)`) and, with `--outputs`, every `data-out` block from a fresh run; everything else stays byte-identical; prints `updated <paper>: <n> blocks`.
  - `scan [--repo <root>] [--deny <file>] FILE...`: the private-name and absolute-path checks on any text file (comment drafts, `numbers.json`, example sources).
  - Failure messages (exact prefixes, pinned by the lit test), with `<i>` counting `<pre>` blocks from 1 in document order and `<n>` 1-based lines compared after `html.unescape`:
    - `<paper>: block <i>: no data-src, data-out, data-commands or data-wording`
    - `<paper>: block <i>: child element inside a checked block`
    - `<paper>: block <i> (<path>): data-src path not allowed`
    - `<paper>: block <i> (<path>#<region>): region not found`
    - `<paper>: block <i> (<path>#<region>): differs at line <n>: paper '<line>' source '<line>'`
    - `<paper>: block <i> (<path>): output differs at line <n>: paper '<line>' fork '<line>' (run 'paper_code.py update --outputs' and read the diff)`
    - `<paper>: block <i> (<path>): compiler exit <code>, expected <exit>` / `compiler crashed (signal <n>)` / `empty output`
    - `<paper>: block <i>: data-wording block contains fork code`
    - `<source>: does not compile cleanly: <first diagnostic line>`
    - `<header>: quoted but included by no compiled source`
    - `<file>:<line>: marker inside a literal or continuation`
    - `<paper>: inline code '<text>' is not in a checked block` / `names no fork facility`
    - `<paper>: unchecked number '<n>' in section 4`
    - `<paper>: author line is not the placeholder` / `title is not DXXXX R1` / `e-mail address or mailto`
    - `<file>: private name on line <n>` (the name itself is never printed) / `<file>: absolute path '<match>'`
    - `cxx26/papers/.private-names is missing: write it (Task 1) before checking`

- [ ] **Step 1: Write the failing test.** `paper-code.test`; every RUN passes `--deny %S/Inputs/paper-code/deny.txt` (holding `Zyxqv`) and `--repo %S/../../../..`. Fixtures that should pass or fail for one reason carry the placeholder author line and a `DXXXX R1` title.
  - `GOOD`: `good.html` has a `data-src="clang/test/Reflection/macro-examples/Inputs/paper-code/src.cpp#hello"` block (the region holds nested `inner` markers and an inline code `f!(x)` in the prose is a substring of it), a `data-src` region of `src.h` (included by `src.cpp`) and a `data-wording` block. `check` exits 0.
  - `DRIFT`: `not ... drift.html 2>&1 | FileCheck --check-prefix=DRIFT`: `drift.html: block 1 (clang/test/Reflection/macro-examples/Inputs/paper-code/src.cpp#hello): differs at line 2: paper '  int b = 2;' source '  int b = 3;'`.
  - One negative RUN per message, each with its fixture: `UNMARKED`, `NOREGION`, `BADPATH` (`data-src="cxx26/papers/snippets/x.h#a"`), `ORPHAN` (`orphan.h` has markers and no compiled file includes it), `WORDING` (`__hover` inside `data-wording`), `CHILD` (`<code>a<span>b</span></code>`), `MARKER` (`marker-bad.cpp` has a marker inside `R"(...)"`), `INLINE` (prose `<code>g!(y)</code>` found in no block; prose `<code>__nonexistent</code>`), `NUMBER` (`section#experience` holds `1476` outside a span), `AUTHOR` (`[AUTHOR NAME, AFFILIATION, EMAIL], Jane Doe`), `TITLE` (`DXXXX R0`), `PRIVATE` (`Zyxqv` in prose: `private name on line <n>` and no `Zyxqv` in the output: `--implicit-check-not=Zyxqv`), `ABSPATH` (`/home/someone/x`), `NODENY` (`--deny %t.missing`: the missing-file message).
  - `ESCAPE`: `escape.cpp` region holds `auto s = R"(<ul class="a">&amp;</ul>)"; bool b = 1 < 2 && 3 > 2;`; `escape.html` holds it escaped; check passes. `cp escape-blank.html %t.html` (same block, empty), `update` on `%t.html`, `check` on `%t.html` passes, and `FileCheck` the file for `&lt;ul class="a"&gt;&amp;amp;&lt;/ul&gt;`.
  - `OUT`: `out.cpp` includes `<__meta/token_locations.h>` and invokes a three-line local `__macro` that calls `mx::__error` on its first token (lit fixture only; papers never use toy macros). `out-good.html` holds `out.cpp:L:C: error: ...` and its caret lines (`data-exit="1"`); check passes, proving the source-directory strip. `out-drift.html` (one column changed): `output differs at line 1`. `out-exit.html` (`data-exit="0"`): `compiler exit 1, expected 0`. `out-empty.html` (`data-grep="no such text"`): `empty output`. `out-stdout.html` (`data-flags="-Xclang -code-completion-at=%s:L:C"`): the block holds the stderr lines, `--- stdout ---` and a `COMPLETION:` line; check passes.
  - `ELSEWHERE`: `rm -rf %t.dir && mkdir %t.dir && cd %t.dir && env LC_ALL=C %python %S/../../../../cxx26/papers/paper_code.py check ... %S/Inputs/paper-code/out-good.html` passes.
  - The `PAPERS` RUN on the real papers is not added here (R0's untagged blocks fail it); Tasks 4 and 5 add it as their red step.
- [ ] **Step 2: Run** `build-llvm/bin/llvm-lit -sv clang/test/Reflection/macro-examples/paper-code.test`. Red: `paper_code.py` does not exist.
- [ ] **Step 3: Implement `paper_code.py`.** Parse with `html.parser.HTMLParser`, recording for each `<pre>` the attributes of its first `<code>` and the raw text span (`getpos()` offsets), so `update` splices text without reformatting the rest. Every compiled `.cpp` also gets `-MD -MF <tmp>.d` (it works with `-fsyntax-only`, probe 2026-12-16), and the union of dependency lists decides the `.h` rule. `.cpp` files quoted by `data-src` that are not `data-out` sources compile once with no `data-flags` and must print nothing.
- [ ] **Step 4: Run** the test (green) and the whole `macro-examples` dir. A second run with `--jobs 1` gives the same result. `check` on the two R0 papers by hand prints `block 1: no data-src ...` and `title is not DXXXX R1` (record in the commit body).
- [ ] **Step 5: Commit** `[docs] paper_code.py: paper code blocks are checked regions of compiled sources`.

### Task 3: Measurement scripts and the numbers check

**Files:**
- Create: `cxx26/dev/macro-examples/measure-compile.sh`, `measure-steps.sh`, `paper-numbers.sh`; `clang/test/Reflection/macro-examples/paper-numbers.test` and its fixtures in `Inputs/paper-code/` (`numbers.json`, `numbers-good.html`).
- Modify: `cxx26/papers/paper_code.py` (`numbers` subcommand). `measure-clangd.sh` is unchanged.

**Interfaces:**
- `measure-compile.sh <clang++> <example> <count>` prints `example count compile_ms main_ms`:
  - `compile_ms`: the median wall time of three `-fsyntax-only` runs (probe flags, plus the lyra-stub include for `args`) of `gen_large.py <example> <count>` output.
  - `main_ms`: from one extra run with `-Xclang -ftime-trace=<f>.json -Xclang -ftime-trace-granularity=0` (the driver ignores plain `-ftime-trace` with `-fsyntax-only`; probe 2026-12-16). If Task 1 found a trace scope around macro-body evaluation, `main_ms` is the sum of that event's `dur` over all its complete (`"ph": "X"`) events, and the field is named after it. Otherwise (bb61f4ab6df6 has none): take every `"ph": "X"` event whose `args.detail` starts with `<generated file path>:`, sort by start, keep only the outermost (an event starting before the previous kept event ends is skipped), and sum their `dur`. For expression-position invocations this covers the invocation's evaluation and injection (probe: `tex 200`, one outermost `ParseDeclarationOrFunctionDefinition` of 238 ms in a 1857 ms frontend). For namespace-scope declaration macros (`bitflags`, `grammar`, `args`) no event surrounds the body's evaluation (probe: `bitflags 64` 15 ms of 2998 ms; `grammar 60` 1523 ms of injected declarations): the script prints `n/a` for them, and Task 6 files the finding "no `-ftime-trace` event covers expression-macro body evaluation".
  - Any non-zero exit of any run fails the script with `measure-compile: <example>: run <i> failed (exit <code>)`.
- `measure-steps.sh <clang++> <example> <count>` prints `example count min_steps percent`: the smallest `-fconstexpr-steps=N` under which the large file compiles with exit 0 and no diagnostic, by binary search over `[1, 1048576]` (exact: the limit is deterministic and per evaluation, so `min_steps` is the costliest single constant evaluation in the file, which the papers say in those words). If the file fails at 1048576 the script exits 1 (the cost bar is broken). `percent` = `min_steps * 100 / 1048576`, one decimal.
- `paper-numbers.sh <build-llvm dir> <out.json>` refuses to start unless `git status --porcelain --untracked-files=no` is empty and `cxx26/papers/numbers.json` is unmodified. It runs, one at a time, for the eleven examples at their lit sizes (`bitflags 64`, `qty 200`, `json 300`, `html 300`, `format 100`, `tex 200`, `sql 100`, `regex 20`, `grammar 60`, `args 50`, `tr 300`): `measure-clangd.sh`, `measure-compile.sh`, `measure-steps.sh`; logs go to `.superpowers/sdd/slice-6/logs/`. It writes:

  ```json
  {"measured_commit": "<40-hex>", "date": "YYYY-MM-DD",
   "machine": {"nproc": N, "cpu": "<model name>", "mem_gib": N},
   "commands": ["<every command line it ran, in order, repo-relative>"],
   "clangd": {"<ex>": {"count": N, "with_ms": N, "without_ms": N, "delta_ms": N, "nouses_ms": N}},
   "compile": {"<ex>": {"count": N, "compile_ms": N, "main_ms": N or "n/a"}},
   "steps": {"<ex>": {"count": N, "min_steps": N, "percent": "x.y"}},
   "gate": {}, "stress": {}}
  ```

  `gate` and `stress` are filled in Task 6.
- `paper_code.py numbers --fill <json> PAPER...` replaces the text of every `<span data-num="a.b.c">` with the formatted value at that key path, and every `data-commands` block with `"\n".join(commands)`.
- `paper_code.py numbers --check [--no-git] --repo <root> <json> PAPER...` fails with:
  - `<paper>: data-num '<key>' is '<text>', numbers.json has '<value>'` / `data-num '<key>' not in numbers.json`
  - `<paper>: data-commands block differs from numbers.json`
  - `<paper>: 'pending' left in a data-num span or data-commands block`
  - (git half, skipped with `--no-git`) `numbers.json: measured commit <sha> is not an ancestor of HEAD` / `numbers.json: <path> changed after the measured commit` (outside the post-M allowlist of Global Constraints)

- [ ] **Step 1: Write the failing tests.**
  - `paper-numbers.test`: in `%t.repo`, `git init -q`; commit 1 adds `a.txt` and `cxx26/examples/macros/include/macro_examples/x.h`; a copy of the JSON fixture gets commit 1's hash as `measured_commit`. Then, each followed by `numbers --check`:
    - commit 2 changes `cxx26/papers/p.html`: passes;
    - commit 3 adds a `// paper: begin r` line to `x.h`: passes;
    - commit 4 changes `cxx26/dev/clangd-replay/scenarios/s/expect` from `rename must-contain 5:20` to `rename must-contain 6:20`: passes;
    - commit 5 changes that line to `rename must-contain 6:21 edits`: fails, `numbers.json: cxx26/dev/clangd-replay/scenarios/s/expect changed after the measured commit`;
    - on a fresh copy, commit 2' changes `a.txt`: fails, `numbers.json: a.txt changed after the measured commit`.
    Use `git -c user.name=t -c user.email=t@t commit`. Span cases with `--no-git`: `999` against `1000` gives `data-num 'clangd.html.delta_ms' is '999', numbers.json has '1000'`; `--fill` prints 46178 as `46,178`; a `pending` span gives the pending message.
  - Measurement scripts (shell steps, not lit; minutes each):
    - `measure-steps.sh build-llvm/bin/clang++ tex 200` prints `0 < N < 1048576`; the large file fails with `-fconstexpr-steps=$((N-1))` and passes with `N` (canary).
    - `measure-compile.sh build-llvm/bin/clang++ tex 200` prints `main_ms` > 0 and below `compile_ms`; `bitflags 64` prints `n/a` (unless Task 1 found a trace scope); a deliberately broken copy (`gen_large.py` output plus `int x = nope;`, through a `MEASURE_EXTRA_LINE` environment hook that only the test uses) fails with the run-failed message.
- [ ] **Step 2: Run** them. Red: the scripts and the subcommand do not exist.
- [ ] **Step 3: Implement** the Interfaces.
- [ ] **Step 4: Run** the lit test, the `macro-examples` dir, and the shell checks. Record the `tex 200` `min_steps` and `main_ms` in the commit message.
- [ ] **Step 5: Commit** `[examples] Measurement scripts for the papers: compile time, macro share, step counts, numbers.json`.

### Task 4: The located-diagnostics paper, R1

**Files:**
- Modify: `cxx26/papers/dXXXX-located-diagnostics-for-token-sequence-macros.html`.
- Create: `cxx26/papers/examples/{qty-dimension,json-several,html-end-tag,regex-char,format-capture,tex-letter,sql-note,qty-note,grammar-recover,html-recover}.cpp` (names may change with Task 1's amendments; each is a `data-out` source).
- Modify (markers only, for both papers, one commit): the demos and headers quoted below and in Task 5.
- Modify: `paper-code.test` (the `PAPERS` RUN, this paper).
- Create: `.superpowers/sdd/slice-6/claims-located.md`.

**Interfaces:**
- Consumes: `landed.md` (Task 1), `paper_code.py` (Tasks 2-3). Numbers are `<span data-num="...">pending</span>` and the commands block holds `pending` until Task 6.
- Produces: the sections and quotes below. Every `data-out` file is at most 15 lines: `#include <macro_examples/<name>.h>` (and the minimum `std` headers), the declarations the invocation needs, and the invocation. The paper shows the file as a `data-src` block (region `use`) followed by its `data-out` block.

  | Section | Content | Quotes |
  |---|---|---|
  | 1 Introduction | R0's motivation, plus: eleven examples were built on the API; what they produce (shortened table from the design's "What the examples produce") | `qty-dimension.cpp` + output: error on `+` with the operands' range notes (`3 km` length, `2 s` time) |
  | 2.1 Token locations | R0 text; `html!`'s touching-tokens rule as a use of `__token_end`/`__token_begin` | `html.h` region `touching` |
  | 2.2 Located reports and continued evaluation | R0 text; several errors in one evaluation | `json-several.cpp` + output (duplicate key with the note at the first, trailing-comma warning); a second block, same file, `data-flags="-fdiagnostics-parseable-fixits"`, `data-grep="fix-it:"` |
  | 2.3 Ranges and fix-its | two-token reports underline a range; fix-it kinds | `html-end-tag.cpp` + output (mismatched end tag, note at the start tag, replace fix-it) |
  | 2.4 Positions inside a token (K5) | `token_slice`: offsets count the spelling with quotes and prefix; an empty slice is an insertion point (#575) | `regex-char.cpp` + output (one-character caret inside the pattern); `regex.h` region `slice-error` |
  | 2.5 Located identifiers (K6) | an identifier made from a slice keeps its position: C++ errors, typo correction and the editor land inside the string | `format-capture.cpp` + output (`use of undeclared identifier 'countre'; did you mean 'counter'?` inside the string, or without the suggestion if slice 4's M2 dropped it); `format.h` region `capture`; `tex-letter.cpp` + output in **both** branches: **candidate**, the caret under `q` of `4qc` (`{L:Cq-L:Cq+1}` shown by the caret line); **fallback**, the error at the start of the `4qc` token, and the prose says letters inside a numeric token keep the token's position |
  | 2.6 Notes at a declaration (K8) | `report_note(info, ...)` | `sql-note.cpp` + output (`column 'age' declared as 'int'` at the member, `data-grep` keeping the user-file lines); `qty-note.cpp` + output (`unit 'km' declared here`) |
  | 2.7 After a located error: the recovery expansion (K11) | the rule (only after located errors and only when the body returned; diagnostics from the recovery are real; the program stays ill-formed); where it applies and where not | `grammar-recover.cpp` + output (only `Undefined rule 'trem'`, no cascade); `html-recover.cpp` + output (the end-tag error and the hole's undeclared-name error); `grammar.h` region `recover` |
  | 2.8 Interaction with P2758R5 | R0 text, unchanged in substance | none |
  | 2.9 Design alternatives | R0 table plus: offsets as extra arguments of every report (rejected: every facility grows them; a slice works wherever a token does); `std::meta::id` with a location argument (rejected: the location must come from a user token) | none |
  | 3 Proposed wording | R0 text plus synopses for `token_slice`, `located_identifier`, `report_note(info, string_view)`, `recovery_expansion(token_sequence)` in R0's Mandates/Effects style; K2's evaluation sentence | `data-wording` blocks |
  | 4 Implementation experience | fork spelling (`__slice`, `__id`, `__note`, `__recover`); slice 4's representation and its limits; caps (4096-byte messages); #585's sentence; the examples as tests (`clang/test/Reflection/macro-examples/*.cpp`); the numbers (Task 6): compile time, macro share and costliest-evaluation steps per example | `data-commands` block; tables of `data-num` spans |
  | 5 Open questions | R0's, plus: slice offsets in bytes or characters; whether a located identifier may differ from the slice's text (the fork refuses; mapped `json!` keys land in the header); whether recovery is standard or QoI | none |
  | 6 References | R0's, plus P2996 for `std::meta::id`; the test files of K5/K6/K8/K11 as landed | none |
  | Revision history | `R1 (<date>): rewritten around eleven example macros compiled against the fork; positions inside tokens, located identifiers, notes at declarations, recovery expansion; numbers re-gathered on <M short sha>. R0 reported ...` | none |

- [ ] **Step 1: Red.** Add the `PAPERS` RUN for this paper to `paper-code.test` (default deny-list path, so the executor's private list is used; the RUN carries `REQUIRES: shell` only if lit needs it). Run: red (R0 blocks, R0 title).
- [ ] **Step 2: Claims rows,** in `claims-located.md`, format `| # | section | sentence (verbatim from the paper) | kind: data-out / lit / replay / gtest / probe | locator | command | observed |`. A lit backing is a positive CHECK line or an `expected-` line on a RUN that prints it (never a `CHECK-NOT`, an `--implicit-check-not` or a RUN with empty output). A probe row records its command and output. A claim with no backing and a failing probe is a finding: file it and drop or reword the claim.
- [ ] **Step 3: Markers for both papers** (this table and Task 5's), then the whole `macro-examples` dir and the full replay. A replay pin that moved only because of a marker line is re-pinned in the same commit (digits only), with the reason in the commit body; any other change stops the task.
- [ ] **Step 4: Write the paper and the example files.** Fill blocks with `update --outputs`. Read every output before keeping it: it must show what the prose says (the caret under the right character, the note at the right line). An output that contradicts the prose is a finding.
- [ ] **Step 5: Reconcile claims.** Every row's sentence is in the final paper verbatim, and every behavioural sentence of the paper has a row; fix the table or the paper until both hold.
- [ ] **Step 6: Green.** `paper-code.test` and the whole `macro-examples` dir pass. Every `data-num` span and the commands block read `pending`.
- [ ] **Step 7: Commits** `[examples] Paper region markers in the examples` (markers and re-pins) and `[docs] Located-diagnostics paper R1: the examples, positions inside tokens, located identifiers, notes at declarations, recovery`.

### Task 5: The editor paper, R1

**Files:**
- Modify: `cxx26/papers/dXXXX-editor-roles-and-completion-for-token-sequence-macros.html`.
- Create: `cxx26/papers/examples/{kinds,sql-roles,sql-failed-roles,html-refs,records,tex-hover,tex-snippet,sql-complete,format-complete,g1-using-std,g1-member}.cpp` (names may change with Task 1).
- Modify: `paper-code.test` (add this paper to `PAPERS`).
- Modify: `cxx26/examples/macros/README.md`: a "Papers" paragraph (where the papers are, that `paper-code.test` checks their code, that `cxx26/dev/macro-examples/paper-numbers.sh` refreshes the numbers). It is written here, before M.
- Create: `.superpowers/sdd/slice-6/claims-editor.md`.

**Interfaces:**
- Consumes: `landed.md`, the checker, Task 4's markers (no new markers here; if one is unavoidable, run `update --outputs` on both papers and read the diff).
- Produces: the outline below. Editor behaviour (hover cards, definition targets, rename edits) is prose backed in the claims table by replay `expect` lines or ClangdTests names; the compiler side of each record is a `-R` remark output block.

  | Section | Content | Quotes |
  |---|---|---|
  | 1 Introduction | R0 text; the editor goal; one table of what each example gets in the editor | none |
  | 2.1 Roles (K1) | the kind list; why no `property`/`comment` kind (fork experience) | `sql-roles.cpp` + `-Rmacro-role` output (`kind=24` on keywords); `sql.h` region `keyword-role` |
  | 2.2 Records on macro-reported failure (K2) | roles and references stay while the input has a located error; evaluation failures deliver nothing; completion candidates never come from a failed expansion; one paragraph cross-referencing the recovery expansion (Deviations) | `sql-failed-roles.cpp` + output (the located error, then the role remarks) |
  | 2.3 Tokens that mean a C++ entity (K3) | `editor_reference(..., rename_through)`; why `sql!` columns rename through and `html!` tags or `qty!` units do not | `html-refs.cpp` + `-Rmacro-record` output (`data-grep="macro reference"`); `sql.h` region `refers-to` |
  | 2.4 DSL-local names (K4) | end tag to start tag, alias to `AS u`; rename of the pair; definition and highlight only | `html.h` region `link`; prose backed by replay `rename-tag-pair` |
  | 2.5 Hover text (K9) | data keys (`tr!`) and computed text (`tex!`: the formula in Unicode and its value), innermost first | `tex-hover.cpp` + `-Rmacro-record` output (`data-grep="macro hover"`) |
  | 2.6 Completion and snippets (K10) | R0's completion text; snippet flag and plain-text fallback | `tex-snippet.cpp` + output (`data-flags="-Rmacro-role -Xclang -code-completion-at=%s:L:C"`, `data-grep="macro completion"`): `insert=frac{$1}{$2} ... snippet=1` |
  | 2.7 Completion while typing (recommended practice) | while a completion token is present the macro reports no errors, treats unfinished constructs as closed, and injects the C++ piece holding the completion token; it may read input after the cursor | `sql.h` region `completing`; `sql-complete.cpp` + completion output (columns of the table named after the cursor) |
  | 2.8 Completion inside string literals (K7) | **implemented:** whole literal and cursor offset; the macro mints a completion token; `format!("{cou|}")` completes `count`. **Limit:** what the fork delivers (Task 1's facts) and R0's recommended initial scope | `format-complete.cpp` in **both** branches, `data-flags="-Rmacro-role -Xclang -code-completion-at=%s:L:C"`. Implemented: `data-grep="COMPLETION: count || macro completion"` shows `COMPLETION: count : [#int#]count`. Limit: the file also holds `format!(R"({cou|})")` at the completion point; `data-grep` keeps the remark or error the limit facts name for the raw literal and ordinary `COMPLETION:` lines that prove the run happened (never an empty or absence-only block); `format.h` region `complete` (implemented only) |
  | 2.9 When records disagree; precedence | disagreeing expansions show nothing; role, then entity kind, for colour; link, then entity, for navigation and rename; hover = entity plus texts | none |
  | 2.10 Rename when the editor cannot see every occurrence | the refusal rule; inside a string the bytes are edited; inside another token: **candidate**, refused with a reason naming the location; **fallback**, the letter has no position and is not offered (backing per branch in the claims table: the RenameTests name of each); names an expression macro generated (`parse_<rule>`, `args!` dashed members) are refused (#573, replay `rename-dry-run` and the `parse_term` step) | none |
  | 2.11 Kinds, modifiers and stability | the position (Deviations) | `kinds.cpp` region `values` (`static_assert(int(mx::__semantic_token_kind::event) == 28);` and so on for every kind and modifier bit), proposed names as `data-wording` |
  | 2.12 Lookup of `name!(...)` and `name(...)` | the fork deviation: `name!(...)` keeps only macros, `name(...)` only non-macros (ADL included), member calls too (#581), an operator macro named explicitly gets the operator-syntax error; why (`format!` with `using namespace std;`); raised for the P4380 authors | `g1-using-std.cpp` (compiles cleanly: `std::format` and `format!` side by side) and `g1-member.cpp` + output (the member-call refusal) |
  | 2.13 Design alternatives | R0 table plus: a per-DSL plugin for references; macro-returned record lists (a second output protocol) | none |
  | 3 Proposed wording | R0's role and completion wording with the named kinds and modifiers (no LSP citation); `editor_reference`, `editor_link`, `editor_hover`, `editor_completion(..., bool snippet)`, `completion_offset` (implemented only); revised recommended practice: records of an expansion that failed only by located errors are presented, conflicting records are dropped, completion while typing, candidates only from successful expansions; the stability note | `data-wording` blocks |
  | 4 Implementation experience | transport: private remarks intercepted and hidden by clangd (`-Rmacro-role`, `-Rmacro-record`), the remark formats and statuses shown by a `data-out` of `records.cpp` with `-Rmacro-role -Rmacro-record` and `data-grep="remark: macro"`; caps; the record table consulted before the selection tree; preamble/PCH records not shown; the serialized-transport and legend argument for append-only values; numbers (Task 6): clangd cost, gate counts, stress | `data-commands` block; `data-num` tables |
  | 5 Open questions | R0's, revised: fixed values or names only; `rename_through` as a flag or a separate facility; snippet syntax in the standard or not; completion inside literals (limit branch: "should completion inside a literal be required, given <the limit facts>?"); G1 lookup; **a facility that links a name a macro makes to the user tokens it came from (#573: `parse_<rule>`, dashed `args!` members)** | none |
  | 6 References | R0's, plus the replay scenarios `example-*` and the ClangdTests suites that landed | none |
  | Revision history | `R1 (<date>): rewritten around eleven example macros; role kinds, records on failure, entity references, links, hover text, snippets, completion inside literals (implemented | documented limit: <one-line reason from Task 1>), completion-while-typing practice, kind stability, lookup deviation; numbers re-gathered on <M short sha>. R0 reported ...` | none |

- [ ] **Step 1: Red.** Add the editor paper to `PAPERS`; run: red.
- [ ] **Step 2: Claims rows** in `claims-editor.md`, format and rules of Task 4 Step 2. Replay rows name `scenario`, `label` and the `expect` line; gtest rows name `Suite.Test`.
- [ ] **Step 3: Write** the paper, the example files and the README paragraph; fill with `update --outputs`; read every output against the prose.
- [ ] **Step 4: Reconcile claims** as Task 4 Step 5.
- [ ] **Step 5: Green:** `paper-code.test` and the `macro-examples` dir. Every `data-num` span and the commands block read `pending`.
- [ ] **Step 6: Commit** `[docs] Editor paper R1: the examples, the new record kinds, completion while typing, kind stability, lookup`.

### Task 6: Gate on the measured commit, numbers, fill

**Files:**
- Create: `cxx26/papers/numbers.json`.
- Modify: both papers (`numbers --fill`, Date, revision history's `<M short sha>`); `paper-code.test` (a permanent `numbers --check --no-git` RUN).

**Interfaces:**
- Consumes: Tasks 3-5. M = HEAD at the start of this task; `git status --porcelain --untracked-files=no` is empty.
- Produces: `numbers.json` with every key the papers use, plus:

  ```json
  "gate": {"check_clang": {"passed": N, "unsupported": N, "xfail": N, "failed": 0, "log": "<file name>"},
           "clangd_unittests": N, "clangd_lit": {"passed": N, "unsupported": N},
           "libcxx": {"passed": N, "unsupported": N}, "replay": {"scenarios": N, "fail": 0},
           "examples_ctest": "N/N"},
  "stress": {"lsp_iterations": N, "navigation_requests": N, "completion_requests": N, "lsp_failures": 0,
             "cc1_runs": N, "cc1_failures": 0}
  ```

- [ ] **Step 1: Gate on M,** in order, stopping at the first failure, logs in `.superpowers/sdd/slice-6/logs/` (if `build-llvm` is stale against M, build first under the Builds rule and say so):
  1. `nice ninja -C build-llvm -j6` (a no-op or finishes)
  2. `nice ninja -C build-llvm -j6 clang-test-depends ClangUnitTests ClangdTests`
  3. `cxx26/dev/testrun.sh check-clang` (includes both new lit tests), in the background with a DONE marker
  4. ClangdTests (all)
  5. clangd lit
  6. libc++ `libcxx/test/std/experimental/token-injection libcxx/test/libcxx/meta` at `std=c++29`, cache wiped
  7. the full replay (count and FAIL greps)
  8. `ninja -C build-examples -t clean`, then the examples build with ctest
  9. stress: `python3 cxx26/dev/clangd-stress/lsp_probe.py build-llvm/bin/clangd --clang build-llvm/bin/clang --mode all`, in the background; record its total summary
  A failure is a finding against an earlier slice: file it, stop, report. This slice does not fix code.
- [ ] **Step 2: Measure.** `bash cxx26/dev/macro-examples/paper-numbers.sh build-llvm cxx26/papers/numbers.json` alone on the machine, in the background with a DONE marker. Add `gate` and `stress` from Step 1, and append the exact gate and stress command lines to `commands`. `python3 -I cxx26/papers/paper_code.py scan cxx26/papers/numbers.json` passes.
- [ ] **Step 3: Check the bar.** Every `steps.*.percent` below 100 (the script already fails otherwise). Every `clangd.*.delta_ms` over 1000 has an issue (list them in the #563 comment; the paper gives the cause in one sentence). If `compile.*.main_ms` is `n/a` for any example, file the trace-event finding (Task 3) and link it.
- [ ] **Step 4: Fill.** `numbers --fill cxx26/papers/numbers.json cxx26/papers/*.html`; set the Date and the short SHA of M; `grep -c 'pending' cxx26/papers/*.html` prints 0 for both.
- [ ] **Step 5: Permanent RUN.** Add `RUN: %python .../paper_code.py numbers --check --no-git --repo %S/../../../.. %S/../../../../cxx26/papers/numbers.json <both papers>` to `paper-code.test`.
- [ ] **Step 6: Verify.** `numbers --check --repo . cxx26/papers/numbers.json cxx26/papers/*.html` (git half included) passes; `paper-code.test` passes.
- [ ] **Step 7: Commit** `[docs] Papers: implementation-experience numbers measured on <M short sha>`.

### Task 7: Review, close

**Files:**
- Modify: post-M allowlist paths only (review fixes).

- [ ] **Step 1: Fresh review, one reviewer per paper** (a fresh subagent on the most capable model, with repository access). Brief, in this order:
  1. From the paper alone, build your own list of every behavioural, numeric and limit claim (a sentence each).
  2. Then read `claims-<paper>.md` and `landed.md`; diff your list against the table; report the count of claims the table lacks.
  3. For every claim, run its backing: `build-llvm/bin/llvm-lit -sv <file>` for lit rows (and confirm the cited line is a positive check), `--gtest_filter=<Suite.Test>` for gtest rows, the full replay once (log outside the tree) and then confirm the cited `expect` line exists and its scenario has no FAIL, the probe command for probe rows.
  4. Report: claims without backing, claims the fork contradicts, quotes that do not show what the prose says, wording that conflicts with the fork without saying so, the author line and title, private names (run `paper_code.py scan`).
- [ ] **Step 2: Fix or file.** Prose fixes go in the paper (post-M allowlist; re-run `paper-code.test` and `numbers --check`). A behaviour the paper needs and the fork lacks is filed as an issue and the claim becomes a limit or an open question; nothing is built. A fix outside the allowlist repeats Task 6 on a new M.
- [ ] **Step 3: Final checks.** `paper-code.test`, `paper-numbers.test` and the whole `macro-examples` dir pass; `numbers --check` (git half) passes; `paper_code.py check` with the real deny-list passes.
- [ ] **Step 4: Neovim spot check.** Copy `cxx26/papers/examples/sql-roles.cpp` to a scratch directory under `$T` with a `compile_flags.txt` holding the probe flags (absolute include paths), run `cxx26/dev/nvim-check/run.sh <copy> <out>`: the `SELECT` and `FROM` the paper describes are `keyword` tokens. One line for the closing comment.
- [ ] **Step 5: Close** (the executor's job, after advisor validation; the plan writer does not close). Every comment is drafted to a file outside the tree and passes `paper_code.py scan` first.
  - Ask the advisor to validate the slice: the two papers, the claims tables, the review findings and outcomes, the gate and numbers.
  - Push `cxx29` with `git -c credential.helper= -c credential.helper='!/usr/bin/gh auth git-credential' push -q origin cxx29` and confirm `git ls-remote origin cxx29` equals HEAD.
  - Then, chained with `&&`: tick #563's checklist; comment on #563 (drift-check amendments, this plan's rulings, the claims summary: rows per paper, probes run, findings filed; the gate table; the numbers table with M; the review outcome); close #563; tick slice 6 on #565.
  - Ask the advisor to validate the epic: every slice issue, #594, #586 and every folded gap issue closed (`gh issue list -R spwn02/clang-cxx26 --state open --label cxx29` lists none of them; #566 and #567 are out of scope).
  - Then comment on #565 (one paragraph per slice, the paper paths) and close it.
- [ ] **Step 6: Notes.** Update the suite's project memory note and its index line (epic closed, the papers' paths, M, the measurement commands, open findings), and the planning ledger's slice-6 row.

---

## Coverage

| Item (source) | Where |
|---|---|
| Drift check against slices 1-5 and #594 (incl. #573 handoff, trace event) | Task 1 |
| Deny-list, author line, title R0 to R1, no URLs, no absolute paths | Task 1 Step 4; Task 2 (checker, fixtures); Global Constraints |
| Examples replace the toy examples in both papers (#563 checklist 1) | Tasks 4, 5 |
| Every quoted block compiles; quotes equal the source; inline code and tables checked | Task 2 (`paper-code.test`), Tasks 4-5 (`PAPERS` RUN) |
| Which examples each paper quotes, and where | Task 4 table, Task 5 table |
| Recommended practice: completion while typing | Task 5 §2.7 + wording |
| Recommended practice: records on macro-reported failure (K2) | Task 5 §2.2 + wording; Task 4 one sentence |
| Recovery expansion (K11), placement ruling | Deviations; Task 4 §2.7; Task 5 §2.2 cross-reference |
| Role-kind and enum-stability position incl. modifiers and vendor kinds (#563 checklist 3) | Deviations; Task 5 §2.11, §3, §4 |
| K5, K6 (both branches), K8 in the located-diagnostics paper | Task 4 §2.4-2.6 |
| K1, K2, K3, K4, K9, K10 in the editor paper | Task 5 §2.1-2.6 |
| K7 or its documented limit (non-vacuous output both ways) | Task 5 §2.8 |
| #573 derived-name question handed over by the gaps plan | Task 1 row; Task 5 §2.10, §5 |
| G1 deviation incl. member calls (#581) | Task 5 §2.12 |
| Transport (private remarks, `MacroRecord` group) | Task 5 §4 (`records.cpp` output); Task 4 §4 |
| Numbers on one commit, reproducible commands (#563 checklist 5) | Task 3, Task 6 |
| clangd cost, compile time + macro share, step counts, gate counts, stress | Task 3, Task 6 |
| Revision history updated | Tasks 4, 5 tables; Task 6 Step 4 |
| Fresh review against the fork, independent claim list | Task 7 Steps 1-2 |
| Missing behaviour is a finding, not built | Global Constraints; Tasks 4-7 |
| Close #563, then #565, after advisor validation | Task 7 Step 5 |
| Epic and memory/handoff notes | Task 7 Steps 5-6 |
| Review Focus 1-5 | Task 2 (DRIFT, ESCAPE, ELSEWHERE), Task 3 (`paper-numbers.test`), Tasks 4-5 (branch outputs) |
| Record-kind tests (disagree, PCH, module, preamble) | not applicable: no new record kind |
