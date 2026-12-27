// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++2d %t/header-first.cpp %t/header-after.cpp %t/header-main.cpp -o %t/header
// RUN: %t/header
// RUN: %clangxx -std=c++2d -O2 %t/header-first.cpp %t/header-after.cpp %t/header-main.cpp -o %t/header
// RUN: %t/header
// RUN: %clangxx -std=c++2d %t/body-true.cpp %t/body-eq.cpp %t/body-main.cpp -o %t/body
// RUN: %t/body
// RUN: %clangxx -std=c++2d -O2 %t/body-true.cpp %t/body-eq.cpp %t/body-main.cpp -o %t/body
// RUN: %t/body

// The mangled name of a function template whose requires-clause holds a match
// that holds a lambda-expression is made from what the code of the lambda is
// (see match-expression-mangle-lambda-attribute.cpp), not from the number of
// its closure type in the translation unit, which a lambda that precedes it
// changes, and is not what tells two lambdas apart.

//--- header.h
#pragma once
template <class T> requires (match (T{}) { case _ => [] { return true; }(); })
int shared(T) { static int counter = 0; return ++counter; }
template <class T> requires (match (T{}) { case _ => [] { return false; }(); } || sizeof(T) == 4)
int shared(T, short) { static int counter = 100; return ++counter; }

//--- header-first.cpp
#include "header.h"
int first() { return shared(1) + shared(1, short(2)) * 1000; }

//--- header-after.cpp
// Lambdas in the signatures of other templates come first, as they do in a
// translation unit that includes other headers before this one.
template <class T> requires (match (T{}) { case _ => [] { return 1; }() == 1; })
int before1(T) { return 1; }
template <class T> requires (match (T{}) { case _ => [] { return 2; }() == 2; })
int before2(T) { return 2; }
// They are used first, and their lambdas get the first numbers.
int before() { return before1(1) + before2(1); }
#include "header.h"
int after() { return shared(1) + shared(1, short(2)) * 1000 + before() - 3; }

//--- header-main.cpp
int first();
int after();
int main() {
  // The templates are the same in both translation units: one counter each.
  if (first() != 1 + 101 * 1000)
    return 1;
  if (after() != 2 + 102 * 1000)
    return 2;
  return 0;
}

//--- body-true.cpp
template <class T> requires (match (T{}) { case _ => [] { return true; }(); })
int att(T) { return 4; }
int from_true() { return att(1); }

//--- body-eq.cpp
// The same signature but for the body of the lambda: a function template of
// its own, that a translation unit of the other is not to be linked with.
template <class T> requires (match (T{}) { case _ => [] { return 1 == 1; }(); })
int att(T) { return 6; }
int from_eq() { return att(1); }

//--- body-main.cpp
int from_true();
int from_eq();
int main() { return from_true() * 10 + from_eq() == 46 ? 0 : 1; }
