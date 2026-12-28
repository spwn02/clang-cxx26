// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2

// The closure type of a lambda-expression leaves the body of a do-expression,
// the arm of a match and the body of another lambda with the value that they
// have. What names it after them in a copy of a handler names the type of the
// copy: it named the one that was parsed ("no viable conversion from
// '(lambda)' to '(lambda)'").

struct Q {
  int a, b;
};

// The number of the calls for one type: the lambda has one type, whatever the
// number of the alternatives.
template <class F> int count(F f) {
  static int calls;
  return f() * 10 + ++calls;
}
template <class F> F pass(F f) { return f; }
template <class F> struct Wrap {
  F f;
  int get() { return f(); }
};

int fromDo(Q q) {
  if (case [0, int v] or [int v, 0] = q) {
    auto l = do { do_return [v] { return v; }; };
    return count(l);
  }
  return -1;
}

int fromNestedDo(Q q) {
  if (case [0, int v] or [int v, 0] = q) {
    auto l = do {
      auto inner = do { do_return [v] { return v; }; };
      do_return inner;
    };
    return count(pass(l));
  }
  return -1;
}

int fromMatch(Q q) {
  if (case [0, int v] or [int v, 0] = q) {
    auto l = match (v) { case _ => [v] { return v; }; };
    return count(l);
  }
  return -1;
}

int fromLambda(Q q) {
  if (case [0, int v] or [int v, 0] = q) {
    auto l = [v] { return [v] { return v; }; }();
    return count(l);
  }
  return -1;
}

int inClass(Q q) {
  if (case [0, int v] or [int v, 0] = q) {
    auto l = do { do_return [v] { return v; }; };
    Wrap w{l};
    Wrap<decltype(l)> x{l};
    return w.get() * 10 + x.get();
  }
  return -1;
}

template <class T> int inTemplate(T q) {
  if (case [0, int v] or [int v, 0] = q) {
    auto l = do { do_return [v] { return v; }; };
    return count(l);
  }
  return -1;
}

// The type named by an alias, by decltype in a declaration, and as a type of a
// member or of a parameter.
int named(Q q) {
  if (case [0, int v] or [int v, 0] = q) {
    auto l = do { do_return [v] { return v; }; };
    using L = decltype(l);
    L m = l;
    struct A { L x; };
    A a{m};
    auto f = [](decltype(l) x) { return x(); };
    return a.x() * 10 + f(m);
  }
  return -1;
}

// A lambda that a lambda holds: in a variable, in a capture.
int held(Q q) {
  if (case [0, int v] or [int v, 0] = q) {
    auto l = [v] { auto k = [v] { return v; }; return k; }();
    auto m = [k = [v] { return v; }] { return k(); };
    auto k = static_cast<decltype(l) &&>(l);
    return count(k) * 100 + count(m);
  }
  return -1;
}

int main() {
  if (fromDo({0, 4}) != 41 || fromDo({5, 0}) != 52)
    return 1;
  if (fromNestedDo({0, 4}) != 41 || fromNestedDo({5, 0}) != 52)
    return 2;
  if (fromMatch({0, 4}) != 41 || fromMatch({5, 0}) != 52)
    return 3;
  if (fromLambda({0, 4}) != 41 || fromLambda({5, 0}) != 52)
    return 4;
  if (inClass({0, 4}) != 44 || inClass({5, 0}) != 55)
    return 5;
  if (inTemplate(Q{0, 4}) != 41 || inTemplate(Q{5, 0}) != 52)
    return 6;
  if (named({0, 4}) != 44 || named({5, 0}) != 55)
    return 7;
  if (held({0, 4}) != 4141 || held({5, 0}) != 5252)
    return 8;
}
