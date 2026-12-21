// RUN: c-index-test -test-load-source all -std=c++29 %s | FileCheck %s

// A statement whose condition has a case condition that selects between
// alternatives (an or-pattern, a braced alternative, a pack of an inferred
// arity) keeps its handler, the rest of its condition and, for a for statement,
// its increment in the instantiations of the condition; they are the cursors
// below the statement all the same, in source order, and the variable of every
// alternative is defined once where it is written.

struct P { int a, b; };
int f(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return v;
  return 0;
}
int g(P p) {
  int t = 0;
  while (case [0, int v] or [int v, 0] = p) {
    t += v;
    p = {1, 1};
  }
  return t;
}
int h(P p) {
  int t = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = p; i += v) {
    t += i;
    p = {1, 1};
  }
  return t;
}

// CHECK: cxx29-or-pattern-handler.cpp:11:5: FunctionDecl=f:11:5 (Definition) Extent=[11:1 - 15:2]
// CHECK: cxx29-or-pattern-handler.cpp:12:3: IfStmt= Extent=[12:3 - 13:13]
// CHECK: cxx29-or-pattern-handler.cpp:12:7: CaseConditionExpr= Extent=[12:7 - 12:40]
// CHECK: cxx29-or-pattern-handler.cpp:12:20: VarDecl=v:12:20 (Definition) Extent=[12:16 - 12:21]
// CHECK: cxx29-or-pattern-handler.cpp:12:31: VarDecl=v:12:31 (Definition) Extent=[12:27 - 12:32]
// CHECK: cxx29-or-pattern-handler.cpp:12:39: DeclRefExpr=p:11:9 Extent=[12:39 - 12:40]
// CHECK: cxx29-or-pattern-handler.cpp:13:5: ReturnStmt= Extent=[13:5 - 13:13]
// CHECK: cxx29-or-pattern-handler.cpp:13:12: DeclRefExpr=v:12:20 Extent=[13:12 - 13:13]
// CHECK: cxx29-or-pattern-handler.cpp:14:3: ReturnStmt= Extent=[14:3 - 14:11]
// CHECK: cxx29-or-pattern-handler.cpp:16:5: FunctionDecl=g:16:5 (Definition) Extent=[16:1 - 23:2]
// CHECK: cxx29-or-pattern-handler.cpp:18:3: WhileStmt= Extent=[18:3 - 21:4]
// CHECK: cxx29-or-pattern-handler.cpp:18:10: CaseConditionExpr= Extent=[18:10 - 18:43]
// CHECK: cxx29-or-pattern-handler.cpp:18:23: VarDecl=v:18:23 (Definition) Extent=[18:19 - 18:24]
// CHECK: cxx29-or-pattern-handler.cpp:18:34: VarDecl=v:18:34 (Definition) Extent=[18:30 - 18:35]
// CHECK: cxx29-or-pattern-handler.cpp:18:42: DeclRefExpr=p:16:9 Extent=[18:42 - 18:43]
// CHECK: cxx29-or-pattern-handler.cpp:18:45: CompoundStmt= Extent=[18:45 - 21:4]
// CHECK: cxx29-or-pattern-handler.cpp:19:5: CompoundAssignOperator=+= Extent=[19:5 - 19:11]
// CHECK: cxx29-or-pattern-handler.cpp:19:5: DeclRefExpr=t:17:7 Extent=[19:5 - 19:6]
// CHECK: cxx29-or-pattern-handler.cpp:19:10: DeclRefExpr=v:18:23 Extent=[19:10 - 19:11]
// CHECK: cxx29-or-pattern-handler.cpp:20:5: CallExpr=operator=:10:8 Extent=[20:5 - 20:15]
// CHECK: cxx29-or-pattern-handler.cpp:24:5: FunctionDecl=h:24:5 (Definition) Extent=[24:1 - 31:2]
// CHECK: cxx29-or-pattern-handler.cpp:26:3: ForStmt= Extent=[26:3 - 29:4]
// CHECK: cxx29-or-pattern-handler.cpp:26:12: VarDecl=i:26:12 (Definition) Extent=[26:8 - 26:17]
// CHECK: cxx29-or-pattern-handler.cpp:26:19: CaseConditionExpr= Extent=[26:19 - 26:52]
// CHECK: cxx29-or-pattern-handler.cpp:26:32: VarDecl=v:26:32 (Definition) Extent=[26:28 - 26:33]
// CHECK: cxx29-or-pattern-handler.cpp:26:43: VarDecl=v:26:43 (Definition) Extent=[26:39 - 26:44]
// CHECK: cxx29-or-pattern-handler.cpp:26:51: DeclRefExpr=p:24:9 Extent=[26:51 - 26:52]
// CHECK: cxx29-or-pattern-handler.cpp:26:54: CompoundAssignOperator=+= Extent=[26:54 - 26:60]
// CHECK: cxx29-or-pattern-handler.cpp:26:54: DeclRefExpr=i:26:12 Extent=[26:54 - 26:55]
// CHECK: cxx29-or-pattern-handler.cpp:26:59: DeclRefExpr=v:26:32 Extent=[26:59 - 26:60]
// CHECK: cxx29-or-pattern-handler.cpp:26:62: CompoundStmt= Extent=[26:62 - 29:4]
// CHECK: cxx29-or-pattern-handler.cpp:27:5: CompoundAssignOperator=+= Extent=[27:5 - 27:11]
// CHECK: cxx29-or-pattern-handler.cpp:27:5: DeclRefExpr=t:25:7 Extent=[27:5 - 27:6]
// CHECK: cxx29-or-pattern-handler.cpp:27:10: DeclRefExpr=i:26:12 Extent=[27:10 - 27:11]
