// Completion of the `case` that begins a case condition (P2688).

struct P { int a, b; };
P points[2];

void conditions(int x, P p) {
  if (true) {}
  if (int y = x; true) {}
  while (true) {}
  for (;true;) {}
  for (;;) {}
  switch (x) {}
  if (x > 1 and true) {}
  if (case [auto v, 0] = p and true) {}
  if (match (x, case 1)) {}
  switch (x && 1) {}
}

namespace N { struct A {}; int match(A, int second); }
int call(N::A a, int x) { return match(a, 1); }

// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:7:7 %s -o - | FileCheck -check-prefix=CONDITION %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:8:18 %s -o - | FileCheck -check-prefix=CONDITION %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:9:10 %s -o - | FileCheck -check-prefix=CONDITION %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:10:9 %s -o - | FileCheck -check-prefix=CONDITION %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:13:17 %s -o - | FileCheck -check-prefix=CONDITION %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:14:32 %s -o - | FileCheck -check-prefix=CONDITION %s
// CONDITION-DAG: COMPLETION: case{{$}}
// CONDITION-DAG: COMPLETION: Pattern : case <#pattern#> = <#subject#>
// CONDITION-DAG: COMPLETION: x : [#int#]x

// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:11:8 %s -o - | FileCheck -check-prefix=RANGE %s
// RANGE: COMPLETION: Pattern : case <#pattern#> : <#range#>

// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:15:17 %s -o - | FileCheck -check-prefix=OPERAND %s
// OPERAND-DAG: COMPLETION: Pattern : case <#pattern#>{{$}}
// OPERAND-DAG: COMPLETION: x : [#int#]x

// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:12:11 %s -o - | FileCheck -check-prefix=NONE %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -code-completion-patterns -code-completion-at=%s:7:7 %s -o - | FileCheck -check-prefix=NONE %s
// NONE-NOT: COMPLETION: {{(Pattern : )?}}case
// NONE: COMPLETION: x : [#int#]x
// NONE-NOT: COMPLETION: {{(Pattern : )?}}case

// `match` is also the name of a function here.
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:20:43 %s -o - | FileCheck -check-prefix=CALL %s
// CALL-DAG: COMPLETION: case{{$}}
// CALL-DAG: COMPLETION: x : [#int#]x
// CALL-DAG: OVERLOAD: [#int#]match(A, <#int second#>)

// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-patterns -code-completion-at=%s:16:16 %s -o - | FileCheck -check-prefix=NONE %s
