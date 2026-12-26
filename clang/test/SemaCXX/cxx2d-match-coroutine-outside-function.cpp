// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A coroutine suspension (or return) is in the body of a function. The hidden
// function that holds the body of a match, or of a do-expression, where the
// context is not a function (namespace scope, a default member initializer, a
// default argument, a variable template) is not one, and has no function scope:
// it is as it was where the match was no context of its own.

int rt(int);

int a = match (1) -> int { case int x => co_await x; }; // expected-error {{'co_await' cannot be used outside a function}}
int b = match (1) -> int { case int x => co_yield x; }; // expected-error {{'co_yield' cannot be used outside a function}}
int c = do { co_await rt(1); do_return 1; }; // expected-error {{'co_await' cannot be used outside a function}}
int d = do { co_return 1; do_return 2; }; // expected-error {{'co_return' cannot be used outside a function}}
int e(int x = match (1) -> int { case int y => co_await y; }) { return x; } // expected-error {{'co_await' cannot be used outside a function}}
template <class T> T f = match (T(1)) -> T { case int x => co_await x; }; // expected-error {{'co_await' cannot be used outside a function}}
struct S {
  int m = match (1) -> int { case int x => co_await x; }; // expected-error {{'co_await' cannot be used outside a function}}
  int n = do { co_await rt(1); do_return 1; }; // expected-error {{'co_await' cannot be used outside a function}}
};

// A suspension or a return that is dropped from the body left it with no
// do_return (a co_return is not one), and the do-expression was of type void:
// what it initializes said so after the error ("cannot initialize a variable of
// type 'int' with an rvalue of type 'void'"). The error is the only one: the
// body that had it is not a body without a result.
int g = do { co_return 1; }; // expected-error {{'co_return' cannot be used outside a function}}
int h = do { co_await rt(1); }; // expected-error {{'co_await' cannot be used outside a function}}
int i = do { co_yield 1; }; // expected-error {{'co_yield' cannot be used outside a function}}
int j(int x = do { co_return 1; }) { return x; } // expected-error {{'co_return' cannot be used outside a function}}
template <class T> T k = do { co_return T(1); }; // expected-error {{'co_return' cannot be used outside a function}}
struct S2 {
  int m = do { co_return 1; }; // expected-error {{'co_return' cannot be used outside a function}}
};
int l = match (1) -> int { case int x => do { co_return x; }; }; // expected-error {{'co_return' cannot be used outside a function}}
// A body that has no do_return, and no suspension, is of type void: it is an
// error to initialize an int with it, which is one error.
int o = do { rt(1); }; // expected-error {{cannot initialize a variable of type 'int' with an rvalue of type 'void'}}
