// RUN: %clang_cc1 -std=c++26 -fsyntax-only -fcxx-exceptions -verify %s

// The contract of a definition that does not repeat it, and the contract of a
// function whose return type is deduced, are made again from the predicate that
// was parsed. A lambda in the predicate has a closure type of its own then, and
// a specialization that it is passed to is the one for that type: it was the
// one for the lambda that was parsed ("no viable conversion").

template <class F> constexpr bool call(F f) { return f(); }
template <class It, class F> constexpr bool allOf(It b, It e, F f) {
  for (; b != e; ++b)
    if (!f(*b))
      return false;
  return true;
}
template <class F> struct Wrap {
  F f;
  constexpr Wrap(F f) : f(f) {}
  constexpr bool get() const { return f(); }
  template <class G> constexpr bool both(G g) const { return f() && g(); }
  struct Inner {
    F f;
    constexpr bool get() const { return f(); }
  };
  constexpr Inner inner() const { return Inner{f}; }
};
template <class F> constexpr auto pass(F f) {
  return [f] { return f(); };
}
template <class T> constexpr bool Always = true;
template <int> struct Int {};

// Each function is one whose contract holds for 1 and not for -1.
constexpr int omitted(const int q) pre(call([&] { return q > 0; }));
constexpr int omitted(const int q) { return q; }

constexpr int range(const int q) pre([&] {
  int a[] = {q, q + 1};
  return allOf(a, a + 2, [](int x) { return x > 0; });
}());
constexpr int range(const int q) { return q; }

constexpr int post(const int q) post(r : call([&] { return r > 0; }));
constexpr int post(const int z) { return z; }

constexpr auto deduced(const int q) post(r : call([&] { return r > 0; })) {
  return q;
}
constexpr auto deducedCopy(const int q)
    post(r : call([r] { return r > 0; })) post(call([=] { return q > 0; })) {
  return q;
}

struct Class {
  int m;
  constexpr int member(const int q) const pre(Wrap{[&] { return q > 0; }}.get());
  constexpr int field() const pre(call([this] { return m > 0; }));
};
constexpr int Class::member(const int q) const { return q; }
constexpr int Class::field() const { return m; }

constexpr int members(const int q)
    pre(Wrap{[&] { return q > 0; }}.both([&] { return q > 0; }))
    pre(Wrap([&] { return q > 0; }).inner().get());
constexpr int members(const int q) { return q; }

constexpr int nested(const int q)
    pre(call(pass([&] { return call([&] { return q > 0; }); })));
constexpr int nested(const int q) { return q; }

constexpr int local(const int q) pre([&] {
  auto l = [&] { return q > 0; };
  using L = decltype(l);
  Wrap<L> w{l};
  struct Holder {
    L l;
  } h{l};
  return call(l) && w.get() && h.l();
}());
constexpr int local(const int q) { return q; }

constexpr int inLambda(int v) {
  return [](const int q) post(r : call([&] { return r > 0; })) {
    return q;
  }(v);
}

template <int V, auto F> concept Holds = requires { typename Int<F(V)>; };
#define CHECK(...)                                                             \
  static_assert(Holds<1, __VA_ARGS__> && !Holds<-1, __VA_ARGS__>)
CHECK([](int v) { return omitted(v); });
CHECK([](int v) { return range(v); });
CHECK([](int v) { return post(v); });
CHECK([](int v) { return deduced(v); });
CHECK([](int v) { return deducedCopy(v); });
CHECK([](int v) { return Class{}.member(v); });
CHECK([](int v) { return Class{v}.field(); });
CHECK([](int v) { return members(v); });
CHECK([](int v) { return nested(v); });
CHECK([](int v) { return local(v); });
CHECK([](int v) { return inLambda(v); });

// A contract that is repeated is the same one, also where it names a member of
// a class in the specialization, a specialization of a member template or of a
// variable template.
int repeated(const int q)
    pre(Wrap{[&] { return q > 0; }}.both([&] { return q > 0; }))
    pre(Wrap([&] { return q > 0; }).inner().get())
    pre(Always<decltype([] { return 1; })>);
int repeated(const int q)
    pre(Wrap{[&] { return q > 0; }}.both([&] { return q > 0; }))
    pre(Wrap([&] { return q > 0; }).inner().get())
    pre(Always<decltype([] { return 1; })>) {
  return q;
}
int other(const int q) // expected-note@+1 {{contract previously specified}}
    pre(Wrap{[&] { return q > 0; }}.both([&] { return q > 0; }));
int other(const int q) // expected-error {{differs in contract specifier}} expected-note@+1 {{in contract specified here}}
    pre(Wrap{[&] { return q > 0; }}.both([&] { return q > 1; }));
