// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The name of what the body of an instance of a partial specialization of a
// variable template declares is made with the mangler, which has an engine of
// its own for what it cannot mangle. The engine of the compilation is not
// silenced meanwhile: what is wrong in a template that is instantiated is told.

auto f() { struct L {}; return L{}; }
template <class T> inline int (*vt)() = nullptr;
template <> inline int (*vt<decltype(f())>)() = do { struct Q { static int n() { return 1; } }; do_return &Q::n; };
template <class T> inline int (*vp)() = nullptr;
template <class T> inline int (*vp<T *>)() = do { struct Q { static int n() { return 2; } }; do_return &Q::n; };

template <class T> struct Check {
  static_assert(sizeof(T) == 0, "told"); // expected-error {{static assertion failed due to requirement 'sizeof(int) == 0': told}} \
                                         // expected-note {{expression evaluates to '4 == 0'}}
};

int use = vp<int *>() + vt<decltype(f())>();
Check<int> check; // expected-note {{in instantiation of template class 'Check<int>' requested here}}
