// A lambda in the body of a do-expression, or of a match, that is not in a
// function (a variable, a default argument, the predicate of a contract
// specifier) of a named module is in the entity that the body is in, as a lambda
// that is not in such a body is. The units of a module (the interface, a
// partition, an implementation unit) define each lambda of a variable with the
// name of the variable, and those of the default arguments and of the
// predicates are as the plain lambdas of those are (local to the unit that uses
// them). Each of them was "_ZNKW1MUlvE_clEv" (or the same name with a number
// that the unit gave to its own lambda): the same weak symbol with the body of
// the unit that was linked first.
//
// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe --precompile %t/p.cppm -o %t/P.pcm
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe --precompile %t/q.cppm -o %t/Q.pcm
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fmodule-file=M:P=%t/P.pcm -fmodule-file=M:Q=%t/Q.pcm --precompile %t/m.cppm -o %t/M.pcm
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fmodule-file=M:P=%t/P.pcm -fmodule-file=M:Q=%t/Q.pcm -fmodule-file=M=%t/M.pcm -c %t/P.pcm -o %t/P.o
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fmodule-file=M:P=%t/P.pcm -fmodule-file=M:Q=%t/Q.pcm -fmodule-file=M=%t/M.pcm -c %t/Q.pcm -o %t/Q.o
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fmodule-file=M:P=%t/P.pcm -fmodule-file=M:Q=%t/Q.pcm -fmodule-file=M=%t/M.pcm -c %t/M.pcm -o %t/M.o
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fmodule-file=M:P=%t/P.pcm -fmodule-file=M:Q=%t/Q.pcm -fmodule-file=M=%t/M.pcm -c %t/impl.cpp -o %t/impl.o
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fmodule-file=M:P=%t/P.pcm -fmodule-file=M:Q=%t/Q.pcm -fmodule-file=M=%t/M.pcm -c %t/main.cpp -o %t/main.o
// RUN: llvm-nm %t/P.o %t/Q.o %t/M.o %t/impl.o %t/main.o | FileCheck %s --check-prefix=NAMES --implicit-check-not=_ZNKW1MUlvE
// RUN: %clangxx %t/P.o %t/Q.o %t/M.o %t/impl.o %t/main.o -o %t/exe
// RUN: %t/exe | FileCheck %s --check-prefix=OUT
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 -fmodule-file=M:P=%t/P.pcm -fmodule-file=M:Q=%t/Q.pcm -fmodule-file=M=%t/M.pcm -c %t/impl.cpp -o %t/impl2.o
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 -fmodule-file=M:P=%t/P.pcm -fmodule-file=M:Q=%t/Q.pcm -fmodule-file=M=%t/M.pcm -c %t/main.cpp -o %t/main2.o
// RUN: %clangxx %t/P.o %t/Q.o %t/M.o %t/impl2.o %t/main2.o -o %t/exe2
// RUN: %t/exe2 | FileCheck %s --check-prefix=OUT

// The lambdas of the variables of the partition, the interface and the
// implementation unit have the names of the variables.
// NAMES-DAG: W _ZNKW1M1aMUlvE_clEv
// NAMES-DAG: W _ZNKW1M1bMUlvE_clEv
// NAMES-DAG: W _ZNKW1M1cMUlvE_clEv

// What each unit computes: 1 * 10, 2 * 100, 3 * 1000 (the variables), 1 * 10 (the
// default argument of the interface), 2 * 100 (of the implementation unit),
// 4 * 7 (of the partition), and the violations of the predicates that each hold
// a lambda (the interface and the partition have one): pre_f(-1) (-1 > 0) and
// pre_g(1) (1 < 0).
// OUT: a=10 b=200 c=3000 dflt=10 dflt_impl=200 dflt_q=28
// OUT: violations=2

//--- p.cppm
export module M:P;
export int rt(int);
export int c = do { int t = rt(3); do_return [t] { return t * 1000; }(); };
//--- q.cppm
export module M:Q;
export int rt(int);
export inline int pre_g(int q) pre(match (q) { case int w => [w] { return w < 0; }(); }) { return q; }
export int dflt_q(int x = match (rt(4)) -> int { case int q => [q] { return q * 7; }(); }) { return x; }
export int get_dflt_q() { return dflt_q(); }
//--- m.cppm
export module M;
export import :P;
export import :Q;
export int a = do { int t = rt(1); do_return [t] { return t * 10; }(); };
export int dflt(int x = match (rt(1)) -> int { case int q => [q] { return q * 10; }(); }) { return x; }
export int get_dflt() { return dflt(); }
export inline int pre_f(int q) pre(match (q) { case int w => [w] { return w > 0; }(); }) { return q; }
export int get_b();
export int get_dflt_impl();
//--- impl.cpp
module M;
int rt(int x) { return x; }
int b = do { int t = rt(2); do_return [t] { return t * 100; }(); };
int get_b() { return b; }
int dflt_impl(int x = match (rt(2)) -> int { case int q => [q] { return q * 100; }(); }) { return x; }
int get_dflt_impl() { return dflt_impl(); }
//--- main.cpp
#include <stdio.h>
import M;
static int violations = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) { ++violations; }
int main() {
  printf("a=%d b=%d c=%d dflt=%d dflt_impl=%d dflt_q=%d\n", a, get_b(), c, get_dflt(), get_dflt_impl(), get_dflt_q());
  pre_f(1); pre_f(-1); pre_g(1); pre_g(-1);
  printf("violations=%d\n", violations);
  return 0;
}
