// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A do-expression with a non-void result type is ill-formed if control can fall
// off the end of its body (every path must exit via 'do_return', ...). In a
// template the body is analysed when it is defined, and the control flow graph
// of a range-based 'for' over a range that depends on a template parameter has
// no condition, nor increment, nor begin and end (it is not known how to
// iterate): the graph was not built, which the analysis took for a body that
// can fall off its end, and rejected every do-expression that holds such a loop.
// The loop is a loop: it may be left, and it may be re-entered.

struct R {
  int v[2] = {1, 2};
  const int *begin() const { return v; }
  const int *end() const { return v + 2; }
};
struct Empty {
  const int *begin() const { return nullptr; }
  const int *end() const { return nullptr; }
};
struct Iter {
  int i;
  int operator*() const { return i; }
  Iter &operator++() { ++i; return *this; }
  bool operator!=(Iter o) const { return i != o.i; }
};
struct Iota {
  int n;
  Iter begin() const { return {0}; }
  Iter end() const { return {n}; }
};

// The reduced case: 'do_return' follows the loop.
template <class T> int after(T r) {
  return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
}
template int after<R>(R);
template int after<Empty>(Empty);
template int after<Iota>(Iota);

// 'do_return' in the loop, and another one after it.
template <class T> int inside(T r) {
  return do -> int {
    for (auto &&t : r)
      do_return t;
    do_return -1;
  };
}
template int inside<R>(R);
template int inside<Iota>(Iota);

template <class T> int inside_if(T r) {
  return do -> int {
    for (auto &&t : r) {
      if (t > 0)
        do_return t;
    }
    do_return 0;
  };
}
template int inside_if<R>(R);

// Nested loops.
template <class T> int nested(T r) {
  return do -> int {
    int s = 0;
    for (auto &&a : r)
      for (auto &&b : r)
        s += a * b;
    do_return s;
  };
}
template int nested<R>(R);

template <class T> int nested_inside(T r) {
  return do -> int {
    for (auto &&a : r) {
      for (auto &&b : r) {
        if (a == b)
          do_return a;
      }
    }
    do_return 0;
  };
}
template int nested_inside<R>(R);

// 'break' and 'continue' leave and re-enter the loop, not the do-expression.
template <class T> int with_break(T r) {
  return do -> int {
    int s = 0;
    for (auto &&t : r) {
      if (t < 0)
        continue;
      if (t == 9)
        break;
      s += t;
    }
    do_return s;
  };
}
template int with_break<R>(R);

// A structured binding, an init-statement, a loop variable of another type.
template <class T> int binding(T r) {
  return do -> int {
    int s = 0;
    for (auto &&[a, b] : r)
      s += a + b;
    do_return s;
  };
}
struct Pair { int a, b; };
struct Pairs {
  Pair v[2] = {{1, 2}, {3, 4}};
  const Pair *begin() const { return v; }
  const Pair *end() const { return v + 2; }
};
template int binding<Pairs>(Pairs);

template <class T> int init_stmt(T r) {
  return do -> int {
    int s = 0;
    for (int k = 1; auto &&t : r)
      s += t * k;
    do_return s;
  };
}
template int init_stmt<R>(R);

// The loop is the last statement of a branch.
template <class T> int branches(T r, bool b) {
  return do -> int {
    if (b) {
      for (auto &&t : r)
        do_return t;
      do_return 1;
    } else {
      do_return 2;
    }
  };
}
template int branches<R>(R, bool);

// A deduced result type, and a result type that depends on the template.
template <class T> auto deduced(T r) {
  return do {
    int s = 0;
    for (auto &&t : r)
      s += t;
    do_return s;
  };
}
template auto deduced<R>(R);

template <class T> T dependent_type(T (&a)[3]) {
  return do -> T {
    T s = 0;
    for (auto &&t : a)
      s += t;
    do_return s;
  };
}
template int dependent_type<int>(int (&)[3]);
template double dependent_type<double>(double (&)[3]);

// The same in a member of a class template, a member template, a generic
// lambda, a lambda in a template.
template <class T> struct Box {
  int member(T r) const {
    return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
  }
  template <class U> int member_template(U r, T) const {
    return do -> int {
      for (auto &&t : r)
        do_return t;
      do_return 0;
    };
  }
  static int stat(T r) {
    return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
  }
};
template int Box<R>::member(R) const;
template int Box<R>::member_template<R>(R, R) const;
template int Box<R>::stat(R);

inline auto generic_lambda = [](auto r) {
  return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
};
inline int use_generic_lambda() { return generic_lambda(R{}) + generic_lambda(Iota{3}); }

template <class T> int lambda_in_template(T r) {
  auto l = [r] {
    return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
  };
  return l();
}
template int lambda_in_template<R>(R);

// A function that is not a template, and a loop whose range does not depend
// on the parameters, are as they were.
inline int not_a_template(R r) {
  return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
}
template <class T> int independent_range(T) {
  return do -> int {
    int s = 0;
    for (auto &&t : R{})
      s += t;
    do_return s;
  };
}
template int independent_range<int>(int);

// 'for' and 'while' with a condition that depends on the template.
template <class T> int dependent_for(T n) {
  return do -> int { int s = 0; for (T i = 0; i < n; ++i) s += 1; do_return s; };
}
template int dependent_for<long>(long);
template <class T> int dependent_while(T n) {
  return do -> int { int s = 0; while (s < n) ++s; do_return s; };
}
template int dependent_while<long>(long);
template <class T> int dependent_do_while(T n) {
  return do -> int { int s = 0; do { ++s; } while (s < n); do_return s; };
}
template int dependent_do_while<long>(long);
template <class T> int dependent_forever(T n) {
  return do -> int { int s = 0; for (;;) { if (s >= n) do_return s; ++s; } };
}
template int dependent_forever<long>(long);

// The negative controls. A body that can fall off its end is still ill-formed,
// at the definition: whatever the range is, the loop can be left.
template <class T> int falls_off_after_loop(T r) {
  return do -> int {
    for (auto &&t : r)
      do_return t;
  }; // expected-error {{control may fall off the end of do-expression with non-void result type 'int'}}
}
template <class T> int falls_off_empty_loop(T r) {
  return do -> int {
    for (auto &&t : r) {
    }
  }; // expected-error {{control may fall off the end of do-expression with non-void result type 'int'}}
}
template <class T> int falls_off_nested(T r) {
  return do -> int {
    for (auto &&a : r) {
      for (auto &&b : r)
        do_return a + b;
    }
  }; // expected-error {{control may fall off the end of do-expression with non-void result type 'int'}}
}
template <class T> int falls_off_one_branch(T r, bool b) {
  return do -> int {
    if (b)
      for (auto &&t : r)
        do_return t;
    else
      do_return 0;
  }; // expected-error {{control may fall off the end of do-expression with non-void result type 'int'}}
}
