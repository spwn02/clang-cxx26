// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A default member initializer that is never used is not instantiated, and
// what the member functions of the local classes of its do-expression use is
// not either: what they use (the variables and the functions) is marked where
// the initializer is used, and not where it is written.

template <class T> int tf() {
  static_assert(sizeof(T) == 99, "tf instantiated"); // expected-error {{tf instantiated}} \
                                                     // expected-note {{evaluates to '1 == 99'}}
  return 1;
}

struct Unused {
  int x = do {
    struct L { static int g() { return tf<char>(); } };
    do_return 0;
  };
};

struct Used {
  int x = do {
    struct L { static int g() { return tf<char>(); } }; // expected-note {{in instantiation of function template specialization 'tf<char>' requested here}}
    do_return L::g();
  };
};
Used u;
