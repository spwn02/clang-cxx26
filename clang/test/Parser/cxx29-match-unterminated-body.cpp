// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A match whose body has no closing brace is not a complete match: the arms
// that were read are not all of them, and checking that they are exhaustive
// reported a missing case of a match that the program does not end (besides
// the missing brace), and the error of the return statement that followed.

int f(int x) { // expected-note {{to match this '{'}}
  return match (x) -> int { // expected-note {{to match this '{'}}
    case 1 => 10;
    case 2 => 20; // expected-error {{expected '}'}} expected-error {{expected '}'}}
