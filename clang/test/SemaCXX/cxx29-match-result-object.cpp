// RUN: %clang_cc1 -std=c++29 -fcxx-exceptions -fsyntax-only -verify %s

// The object that a match creates is checked and destroyed like the result of a
// call and of a do-expression.

struct P { int a, b; };
struct Incomplete; // expected-note 3 {{forward declaration of 'Incomplete'}}
struct Abstract { virtual int f() = 0; }; // expected-note {{unimplemented pure virtual method 'f' in 'Abstract'}}
using Array = int[2];
using Function = int();
class Private {
  ~Private(); // expected-note 3 {{declared private here}}
public:
  int v;
};
Private make();

void result_types(P q) {
  (void)(match (q) -> Incomplete { case _ => throw 1; }); // expected-error {{incomplete result type 'Incomplete' of match expression}}
  (void)sizeof(match (q) -> Incomplete { case _ => throw 1; }); // expected-error {{incomplete result type 'Incomplete' of match expression}}
  (void)(match (q) -> Abstract { case _ => throw 1; }); // expected-error {{an abstract class}}
  (void)(match (q) -> Array { case _ => throw 1; }); // expected-error {{match expression cannot have array result type 'Array' (aka 'int[2]')}}
  (void)(match (q) -> Function { case _ => throw 1; }); // expected-error {{match expression cannot have function result type 'Function' (aka 'int ()')}}
  (void)(match (q) -> Incomplete & { case _ => throw 1; });
  (void)(match (q) -> void { case _ => throw 1; });
  Private *p = new Private(make()); // expected-error {{temporary of type 'Private' has private destructor}}
  Private *r = new Private(match (q) -> Private { case _ => throw 1; }); // expected-error {{temporary of type 'Private' has private destructor}}
}

template <class T> void result_type(P q) {
  (void)(match (q) -> T { case _ => throw 1; }); // expected-error {{incomplete result type 'Incomplete' of match expression}} \
                                                 // expected-error {{match expression cannot have array result type 'int[2]'}} \
                                                 // expected-error {{an abstract class}} \
                                                 // expected-error {{temporary of type 'Private' has private destructor}}
}
template void result_type<P>(P);
template void result_type<Incomplete>(P); // expected-note {{in instantiation}}
template void result_type<Array>(P); // expected-note {{in instantiation}}
template void result_type<Abstract>(P); // expected-note {{in instantiation}}
template void result_type<Private>(P); // expected-note {{in instantiation}}

template <class T> auto chosen(P q) -> decltype((match (q) -> T { case _ => throw 1; }), 1) { return 1; }
template <class T> char chosen(...);
static_assert(sizeof(chosen<P>(P{})) == sizeof(int));
static_assert(sizeof(chosen<Incomplete>(P{})) == 1);
static_assert(sizeof(chosen<Array>(P{})) == 1);

// Constant evaluation runs the destructors where they run otherwise.
struct Logs {
  int v;
  int &log;
  constexpr Logs(int v, int &log) : v(v), log(log) { log = log * 10 + 1; }
  constexpr Logs(const Logs &o) : v(o.v), log(o.log) { log = log * 10 + 3; }
  constexpr ~Logs() { log = log * 10 + 2; }
  constexpr int get() const { return v; }
};
constexpr int take(Logs s) { return s.log = s.log * 10 + 4; }
constexpr int both(int, int &log) { return log = log * 10 + 4; }
constexpr int argument(P q) {
  int log = 0;
  take(match (q) { case [int v, 3] => Logs{v, log}; case _ => Logs{0, log}; });
  return log;
}
static_assert(argument({5, 3}) == 142);
constexpr int discarded(P q) {
  int log = 0;
  (void)(match (q) { case [int v, 3] => Logs{v, log}; case _ => Logs{0, log}; });
  log = log * 10 + 5;
  return log;
}
static_assert(discarded({5, 3}) == 125);
constexpr int in_front(P q) {
  int log = 0;
  both(Logs{1, log}.get() + match (q) { case [int v, 3] => v; case _ => 0; }, log);
  log = log * 10 + 5;
  return log;
}
static_assert(in_front({5, 3}) == 1425);
constexpr int expansion_after_and(P q) {
  int s = 0, log = 0;
  if (case [int v, 3] or [3, int v] = q and Logs{v, log}.get() > 2) {
    template for (auto x : {1, 2}) { s = s * 10 + x * v + log; }
  }
  return s;
}
static_assert(expansion_after_and({4, 3}) == 160 + 20);
static_assert(expansion_after_and({3, 4}) == 160 + 20);
template <class T> constexpr int expansion_after_lambda(T q) {
  int s = 0;
  while (case [int v, 3] or [3, int v] = q and [&](auto k) { return v > k; }(2)) {
    template for (auto x : {1, 2}) { s = s * 10 + x * v; }
    q.a = q.b = 0;
  }
  return s;
}
static_assert(expansion_after_lambda(P{4, 3}) == 48);
static_assert(expansion_after_lambda(P{3, 4}) == 48);

// A handler that names a pack belongs to the pattern of the pack expansion that
// the match is in, also if its type does not depend on a template parameter.
struct L { int v; };
template <class... T> constexpr int packs(P q, T... t) {
  int s = 0;
  ((s = s * 10 + (match (q) { case [int v, 3] => L{t}; case _ => L{0}; }).v), ...);
  ((s = s * 10 + (match (q) -> L { case [int v, 3] or [3, int v] => L{t}; case _ => L{0}; }).v), ...);
  ((s = s * 10 + match (q) { case [int v, 3] => L(t).v; case _ => 0; }), ...);
  return s + (0 + ... + (match (q) { case [int v, 3] => L{t}; case _ => L{0}; }).v);
}
static_assert(packs(P{4, 3}, 1, 2) == 121212 + 3);
template <class... T> void unexpanded(P q, T... t) {
  (void)(match (q) { case _ => L{t}; }); // expected-error {{unexpanded parameter pack 't'}}
}
