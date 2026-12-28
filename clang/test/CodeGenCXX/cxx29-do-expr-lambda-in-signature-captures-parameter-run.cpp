// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2

// The body of a do-expression in the declaration of a function is a block, and a
// lambda in it captures the parameters of the function. The parameters are not
// in a context that the body is in: an explicit capture was "cannot be
// implicitly captured", a capture in the body of an expansion statement was
// "declared in enclosing function", the parameter named by a generic lambda was
// an assertion, and so was the capture of 'this' in an expansion statement (or
// the closure type had a pointer to a class that is not const).

template <class T>
auto explicit_capture(T t) -> decltype(do {
  auto l = [t] { return [t] { return t; }(); };
  do_return l();
}) {
  return t;
}
template <class T>
auto generic(T t) -> decltype(do {
  auto l = [&](auto x) { return t + x; };
  do_return l(1);
}) {
  return t;
}
template <class T>
auto expansion(T t) -> decltype(do {
  template for (auto e : {1, 2}) {
    auto l = [t] { return [t] { return t; }(); };
    do_return do {
      auto k = [&] { return l() + t; };
      do_return k();
    };
  }
  do_return t + 0;
}) {
  return t;
}
template <class T, class... U>
auto pack(T t, U... u) -> decltype(do {
  template for (auto e : {1, 2}) {
    auto l = [&] { return (t + ... + u); };
    do_return l();
  }
  do_return (t + ... + u);
}) {
  return (t + ... + u);
}
template <class T>
auto size(T t) -> decltype(do {
  auto l = [=](auto x) { return t + x; };
  do_return (char (*)[sizeof(l)]) nullptr;
}) {
  return nullptr;
}
auto plain(int p) -> decltype(do {
  auto l = [p] { return p + 1L; };
  do_return l();
}) {
  return p;
}

struct S {
  int v;
  auto member(int t) -> decltype(do {
    template for (auto e : {1, 2}) {
      auto l = [this, t] { return v + t; };
      do_return l();
    }
    do_return 0;
  }) {
    return t + v;
  }
  template <class T>
  auto in_template(T t) const -> decltype(do {
    template for (auto e : {1, 2}) {
      auto l = [=, this] { return t + v; };
      do_return l();
    }
    do_return t + 0;
  }) {
    return t + v;
  }
};

int main() {
  static_assert(__is_same(decltype(explicit_capture('a')), char));
  static_assert(__is_same(decltype(generic(1L)), long));
  static_assert(__is_same(decltype(pack(1, 2, 3L)), long));
  static_assert(sizeof(*size(1)) == sizeof(int) && sizeof(*size('a')) == 1);
  static_assert(__is_same(decltype(plain(1)), long));
  S s{4};
  if (explicit_capture(2) != 2 || generic(3) != 3 || expansion(4) != 4)
    return 1;
  if (pack(1, 2, 3L) != 6 || plain(5) != 5)
    return 2;
  if (s.member(1) != 5 || s.in_template(2L) != 6)
    return 3;
}
