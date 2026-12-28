// RUN: %clang_cc1 -std=c++20 -fblocks -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fblocks -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fblocks -fsyntax-only -verify=expected,cxx29 %s

// A lambda is told that its body names a pack when the body is parsed. The
// statement that names it can be dropped after an error, and nothing in the
// lambda names a pack then: the compiler asserted ("Unable to find unexpanded
// parameter packs", "Pack expansion without parameter packs?"), and without
// assertions the expansion of the call did not end.

template <class... T> constexpr int sum(T... x) { return (0 + ... + x); }

template <int... Ns> int in_expansion() {
  return sum([] {
    int r = 0;
    do { // expected-note {{to match this 'do'}}
      int k = Ns * 2;
      r = k;
    }; // expected-error {{expected 'while' in do/while loop}}
    return r;
  }()...);
}
int use = in_expansion<1, 2, 3>();

template <int... Ns> int without_expansion() {
  return [] {
    do { // expected-note {{to match this 'do'}}
      int k = Ns;
    }; // expected-error {{expected 'while' in do/while loop}}
    return 1;
  }();
}

template <int... Ns> int nested() {
  return [] {
    return [] {
      do { // expected-note {{to match this 'do'}}
        int k = Ns;
      }; // expected-error {{expected 'while' in do/while loop}}
      return 1;
    }();
  }();
}

template <int... Ns> int block() {
  return ^{
    do { // expected-note {{to match this 'do'}}
      int k = Ns;
    }; // expected-error {{expected 'while' in do/while loop}}
    return 1;
  }();
}

// The pack is still named: the lambda is as it was, and so are the errors.
template <int... Ns> int still_named() {
  return sum([] {
    int k = Ns;
    undeclared; // expected-error {{use of undeclared identifier 'undeclared'}}
    return k;
  }()...);
}
template <int... Ns> int not_expanded() {
  return [] { return Ns; }(); // expected-error {{expression contains unexpanded parameter pack 'Ns'}}
}

#if defined(__cpp_do_expressions)
template <int... Ns> int do_expression() {
  return (0 + ... + (do -> int {
    do { // cxx29-note {{to match this 'do'}}
      int k = Ns;
    }; // cxx29-error {{expected 'while' in do/while loop}}
    do_return 1;
  }));
}
template <int... Ns> int do_expression_not_in_fold() {
  return do -> int {
    do { // cxx29-note {{to match this 'do'}}
      int k = Ns;
    }; // cxx29-error {{expected 'while' in do/while loop}}
    do_return 1;
  };
}
#endif
