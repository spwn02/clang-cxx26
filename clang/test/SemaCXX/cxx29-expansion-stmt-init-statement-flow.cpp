// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -Wthread-safety -Wuninitialized -Wunused-variable %s

// The control flow graph of a function has what an expansion statement
// ('template for') declares before its first element: the init-statement and
// the range, and destroys them after its last. The analyses that follow the
// graph see an object that the init-statement declares, and its destructor.

struct __attribute__((capability("mutex"))) Mutex {
  void Lock() __attribute__((acquire_capability()));
  void Unlock() __attribute__((release_capability()));
};
struct __attribute__((scoped_lockable)) MutexLock {
  MutexLock(Mutex *mu) __attribute__((acquire_capability(mu)));
  ~MutexLock() __attribute__((release_capability()));
};

Mutex mu;
int data __attribute__((guarded_by(mu)));

// The lock that the init-statement takes is held by all the elements.
void held_by_the_init_statement() {
  template for (MutexLock lock(&mu); auto v : {1, 2}) {
    data += v;
  }
}

// And is released when the statement ends.
void released_at_the_end() {
  template for (MutexLock lock(&mu); auto v : {1, 2}) {
    data += v;
  }
  data = 0; // expected-warning {{writing variable 'data' requires holding mutex 'mu' exclusively}}
}

void held_around_the_statement() {
  mu.Lock();
  template for (auto v : {1, 2}) {
    data += v;
  }
  mu.Unlock();
}

void not_held() {
  template for (auto v : {1, 2}) {
    data += v; // expected-warning {{writing variable 'data' requires holding mutex 'mu' exclusively}}
  }
}

// What the init-statement reads is read before the first element.
int uninitialized_in_the_init_statement() {
  int t; // expected-note {{initialize the variable 't' to silence this warning}}
  template for (int i = t; auto v : {1, 2}) { // expected-warning {{variable 't' is uninitialized when used here}}
    (void)v;
    (void)i;
  }
  return 0;
}

int initialized_in_the_init_statement() {
  int t;
  template for (int i = (t = 1); auto v : {1, 2}) {
    (void)v;
    (void)i;
  }
  return t;
}
