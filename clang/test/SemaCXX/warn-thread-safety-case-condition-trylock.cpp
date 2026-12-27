// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify -Wthread-safety %s

// P2688R6 [stmt.pre]: a try-lock in the rest of the condition after a case
// condition holds the lock where the condition holds. When the case condition
// has alternatives (an or-pattern) the statement holds the case condition alone
// and the rest is in each alternative: the analysis looked for the try-lock in
// the condition of the statement only, and reported the accesses in the handler
// as unprotected and the unlock as the release of a mutex that was not held.

struct __attribute__((capability("mutex"))) Mutex {
  void lock() __attribute__((acquire_capability()));
  void unlock() __attribute__((release_capability()));
  bool try_lock() __attribute__((try_acquire_capability(true)));
};

struct P { int a, b; };

Mutex mu;
int data __attribute__((guarded_by(mu)));
bool cnd();

void plain(P p) {
  if (case [0, int v] = p and mu.try_lock()) {
    data = v;
    mu.unlock();
  }
}

void expanded(P p) {
  if (case [0, int v] or [int v, 0] = p and mu.try_lock()) {
    data = v;
    mu.unlock();
  }
}

void expanded_after_a_term(P p) {
  if (cnd() and case [0, int v] or [int v, 0] = p and mu.try_lock()) {
    data = v;
    mu.unlock();
  }
}

void expanded_with_an_else(P p) {
  if (case [0, int v] or [int v, 0] = p and mu.try_lock()) {
    data = v;
    mu.unlock();
  } else {
    data = 2; // expected-warning 1+ {{writing variable 'data' requires holding mutex 'mu' exclusively}}
  }
}

void expanded_in_a_conjunction(P p) {
  if (case [0, int v] or [int v, 0] = p and (cnd() and mu.try_lock())) {
    data = v;
    mu.unlock();
  }
}

void expanded_in_a_while(P p) {
  while (case [0, int v] or [int v, 0] = p and mu.try_lock()) {
    data = v;
    mu.unlock();
  }
}

// The lock is acquired on the path where the pattern matched only: it is held
// on one path and not on the other where the paths meet, for the plain pattern
// and for the alternatives alike.

void plain_not_released(P p) {
  if (case [0, int v] = p and mu.try_lock()) { // expected-note {{mutex acquired here}}
    data = v;
  }
} // expected-warning {{mutex 'mu' is not held on every path through here}}

void expanded_not_released(P p) {
  if (case [0, int v] or [int v, 0] = p and mu.try_lock()) { // expected-note 1+ {{mutex acquired here}}
    data = v;
  }
} // expected-warning 1+ {{mutex 'mu' is not held on every path through here}}

// The lock is not held where the pattern does not match.

void expanded_without_a_try_lock(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    data = v; // expected-warning 1+ {{writing variable 'data' requires holding mutex 'mu' exclusively}}
  }
}

void plain_try_lock_before_the_case_condition(P p) {
  if (mu.try_lock() and case [0, int v] = p) { // expected-note {{mutex acquired here}}
    data = v;
    mu.unlock();
  }
} // expected-warning {{mutex 'mu' is not held on every path through here}}

void expanded_try_lock_before_the_case_condition(P p) {
  if (mu.try_lock() and case [0, int v] or [int v, 0] = p) { // expected-note 1+ {{mutex acquired here}}
    data = v;
    mu.unlock();
  }
} // expected-warning 1+ {{mutex 'mu' is not held on every path through here}}
