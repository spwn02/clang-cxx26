// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A do-expression that initializes a block-scope constexpr variable is
// evaluated in a frame of its own (it has no callee), and the variables its
// body declares belong to that frame. Two things used to go wrong there that
// did not at namespace scope, in a constexpr function or in a lambda:
//
//  - a variable the body declares without a statement of the body naming it
//    (the hidden reference a match binds its selector to, the holding
//    variables of a tuple-like binding, a declaration hoisted by
//    `do [k = 5]`) was not found in the frame, so reading it through the
//    match was a read of a non-constant variable;
//  - a temporary lifetime-extended by a variable of the body (`auto &&t =
//    R(2);`) was treated as the initialized variable's own, kept in the
//    temporary itself instead of the frame, and then could not be modified
//    after it was created ("assignment to temporary ... outside the
//    expression that created the temporary").

struct P { int a; int b; };
struct R {
  int v = 0;
  constexpr R(int a) { init(a); } // assigns in a member function called from the constructor
  constexpr void init(int a) { v = a; }
};
constexpr int mk() { return 2; }

// ---- the reductions from #612 ----------------------------------------------

void match_on_a_do_local() {
  constexpr auto x = do {
    int a = 2;
    match (a) {
      case 2 => do_return true;
      case _ => do_return false;
    }
  };
  static_assert(x);
}

void match_on_a_struct_local() {
  constexpr auto x = do {
    P p{2, 3};
    match (p) {
      case [int a, int b] => do_return a + b == 5;
    }
  };
  static_assert(x);
}

void reference_bound_temporary() {
  constexpr auto x = do {
    auto &&t = R(2);
    do_return t.v == 2;
  };
  static_assert(x);
}

// ---- shapes that were accepted: they must stay so --------------------------

void prvalue_selectors() {
  constexpr auto x = do {
    match (mk()) { case 2 => do_return true; case _ => do_return false; }
  };
  static_assert(x);
  constexpr auto y = do {
    match (P{2, 3}) { case [int a, int b] => do_return a + b == 5; }
  };
  static_assert(y);
}

void match_selector_temporary_with_constructor() {
  constexpr auto x = do {
    match (R(2).v) { case 2 => do_return true; case _ => do_return false; }
  };
  static_assert(x);
}

constexpr bool at_namespace_scope = do {
  int a = 2;
  auto &&t = R(a);
  match (a) {
    case 2 => do_return t.v == 2;
    case _ => do_return false;
  }
};
static_assert(at_namespace_scope);

// ---- the same body keeps its meaning wherever it is evaluated --------------

constexpr bool in_a_constexpr_function() {
  return do {
    int a = 2;
    auto &&t = R(a);
    match (a) {
      case 2 => do_return t.v == 2;
      case _ => do_return false;
    }
  };
}
static_assert(in_a_constexpr_function());

// ---- a match that changes a do-local through a reference binding -----------

void match_modifies_a_do_local() {
  constexpr auto x = do {
    P p{2, 3};
    match (p) {
      case [int &a, int b] => a = 7;
    }
    do_return p.a == 7 && p.b == 3;
  };
  static_assert(x);

  constexpr auto y = do {
    int n = 1;
    match (n) {
      case int &r => r += 4;
    }
    do_return n == 5;
  };
  static_assert(y);

  constexpr auto z = do {
    P p{2, 3};
    match (p) {
      case [int &a, int b] => do_return (a = 7) + b == 10;
    }
  };
  static_assert(z);
}

// ---- loops: a body is entered again, and its locals are made again ---------

void match_in_a_loop_body() {
  constexpr auto x = do {
    int sum = 0;
    for (int i = 0; i < 4; ++i) {
      int k = i;
      match (k) {
        case 2 => sum += 10;
        case _ => sum += 1;
      }
    }
    do_return sum == 13;
  };
  static_assert(x);

  constexpr auto y = do {
    int sum = 0;
    int i = 0;
    while (i < 4) {
      auto &&t = R(i);
      match (t.v) {
        case 3 => sum += 100;
        case _ => sum += 1;
      }
      ++i;
    }
    do_return sum == 103;
  };
  static_assert(y);
}

// ---- nested do expressions --------------------------------------------------

void nested_do() {
  constexpr auto x = do {
    int a = 2;
    int b = do {
      int c = a;
      match (c) {
        case 2 => do_return 5;
        case _ => do_return 6;
      }
    };
    auto &&t = R(b);
    do_return t.v == 5;
  };
  static_assert(x);

  constexpr auto y = do {
    auto &&t = R(3);
    do_return do {
      auto &&u = R(t.v + 1);
      do_return u.v == 4;
    };
  };
  static_assert(y);
}

// ---- templates: each instantiation is its own body --------------------------

template <int N>
void in_a_template() {
  constexpr auto x = do {
    int a = N;
    auto &&t = R(a);
    match (a) {
      case N => do_return t.v == N;
      case _ => do_return false;
    }
  };
  static_assert(x);
}
template void in_a_template<2>();
template void in_a_template<5>();

template <class T>
void in_a_type_template() {
  constexpr auto x = do {
    T p{2, 3};
    match (p) { case [int a, int b] => do_return a + b == 5; }
  };
  static_assert(x);
}
template void in_a_type_template<P>();
template void in_a_type_template<const P>();

// ---- other variables the body declares without a statement of its own --------

namespace std {
template <class T> struct tuple_size;
template <int I, class T> struct tuple_element;
}
struct Pair { int a; int b; };
template <> struct std::tuple_size<Pair> { static constexpr int value = 2; };
template <int I> struct std::tuple_element<I, Pair> { using type = int; };
template <int I> constexpr int get(const Pair &p) {
  if constexpr (I == 0) return p.a; else return p.b;
}

void tuple_like_binding() {
  constexpr auto x = do {
    Pair p{2, 3};
    auto [a, b] = p;
    do_return a + b == 5;
  };
  static_assert(x);
}

void init_hoist_declaration() {
  constexpr auto x = do [k = 5] { do_return k == 5; };
  static_assert(x);
}

void temporary_extended_by_a_condition_or_init() {
  constexpr auto x = do {
    int r = 0;
    if (auto &&t = R(4); t.v == 4)
      r = 1;
    for (auto &&u = R(6); r < 2; ++r)
      r += u.v - 5;
    do_return r == 3;
  };
  static_assert(x);

  constexpr auto y = do {
    int &&t = 2;
    t = 5;
    do_return t == 5;
  };
  static_assert(y);
}

// ---- the same initializer in the other places a block scope evaluates it ---

void other_declarations() {
  static constexpr auto s = do {
    int a = 2;
    auto &&t = R(a);
    match (a) { case 2 => do_return t.v == 2; case _ => do_return false; }
  };
  static_assert(s);

  const auto c = do {
    int a = 2;
    auto &&t = R(a);
    match (a) { case 2 => do_return t.v == 2; case _ => do_return false; }
  };
  static_assert(c);

  static constinit auto i = do {
    int a = 2;
    auto &&t = R(a);
    match (a) { case 2 => do_return t.v == 2; case _ => do_return false; }
  };
}

// ---- a temporary the body owns is destroyed where its variable is ----------

struct Tracker {
  int *count;
  constexpr Tracker(int *count) : count(count) {}
  constexpr ~Tracker() { ++*count; }
};

void destroyed_at_the_end_of_its_scope() {
  constexpr auto x = do {
    int count = 0;
    {
      auto &&t = Tracker(&count);
      if (count != 0)
        do_return false;
    }
    do_return count == 1;
  };
  static_assert(x);

  constexpr auto y = do {
    int count = 0;
    for (int i = 0; i < 3; ++i) {
      auto &&t = Tracker(&count);
    }
    do_return count == 3;
  };
  static_assert(y);

  constexpr auto z = do {
    int count = 0;
    match (Tracker(&count)) { case _ => ; }
    do_return count == 1;
  };
  static_assert(z);
}

// ---- what is still not a constant expression --------------------------------

int global;

void still_rejected() {
  // The temporary is the body's own now, but the body still cannot change an
  // object outside the expression.
  constexpr auto x = // expected-error {{constexpr variable 'x' must be initialized by a constant expression}}
      do { auto &&t = R(2); global = t.v; do_return true; }; // expected-note {{a constant expression cannot modify an object that is visible outside that expression}} \
                                                             // expected-note {{in call to '<expression body>'}}

  // ... and an address of the body's temporary is not the expression's value:
  // the temporary lives in the body's frame, so it is gone once the body ends.
  constexpr const int *p = // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                           // expected-note {{read of temporary whose lifetime has ended}}
      do { auto &&t = R(2); do_return &t.v; }; // expected-warning {{returning address of local temporary object}} \
                                               // expected-note {{binding reference variable 't' here}} \
                                               // expected-note {{temporary created here}}
}

// ---- a hoisted declaration does not outlive the initializer ----------------
//
// `do [k = 5]` declares `k` for the whole full-expression the do expression is
// part of, not for its body, so it is gone once the initializer has been
// evaluated and a constexpr variable cannot keep its address. At namespace
// scope that was always rejected; at block scope the address was accepted and
// every later use of it crashed.

int address_of_a_hoisted_variable() {
  constexpr const int *p = // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                           // expected-note {{pointer to 'k' is not a constant expression}}
      do [k = 5] { do_return &k; }; // expected-warning {{temporary whose address is used as value of local variable 'p' will be destroyed at the end of the full-expression}} \
                                    // expected-note {{declared here}}
  return *p;
}

void address_of_a_hoisted_variable_in_a_static_assert() {
  constexpr const int *p = // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                           // expected-note {{pointer to 'k' is not a constant expression}}
      do [k = 5] { do_return &k; }; // expected-warning {{temporary whose address is used as value of local variable 'p' will be destroyed at the end of the full-expression}} \
                                    // expected-note {{declared here}}
  static_assert(*p == 5); // expected-error {{static assertion expression is not an integral constant expression}} \
                          // expected-note {{initializer of 'p' is not a constant expression}} \
                          // expected-note@-4 {{declared here}}
}

void address_of_a_hoisted_class_object() {
  constexpr const R *p = // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                         // expected-note {{pointer to 'k' is not a constant expression}}
      do [k = R(5)] { do_return &k; }; // expected-warning {{temporary whose address is used as value of local variable 'p' will be destroyed at the end of the full-expression}} \
                                       // expected-note {{declared here}}
  static_assert(p->v == 5); // expected-error {{static assertion expression is not an integral constant expression}} \
                            // expected-note {{initializer of 'p' is not a constant expression}} \
                            // expected-note@-4 {{declared here}}
}

void reference_to_a_hoisted_variable() {
  constexpr const int &r = // expected-error {{constexpr variable 'r' must be initialized by a constant expression}} \
                           // expected-note {{reference to 'k' is not a constant expression}}
      do [k = 5] -> const int & { do_return k; }; // expected-warning {{temporary bound to local reference 'r' will be destroyed at the end of the full-expression}} \
                                                  // expected-note {{declared here}}
  static_assert(r == 5); // expected-error {{static assertion expression is not an integral constant expression}} \
                         // expected-note {{read of variable 'r' whose value is not known}} \
                         // expected-note@-4 {{declared here}}
}

// The value of a hoisted declaration is not its address.
void value_of_a_hoisted_variable() {
  constexpr int v = do [k = 5] { do_return k; };
  static_assert(v == 5);
  constexpr R r = do [k = R(5)] { do_return k; };
  static_assert(r.v == 5);
  constexpr int sum = do [a = 2, b = a * 3] { do_return a + b; };
  static_assert(sum == 8);
}

// Inside a function the declaration is the function's own while it runs.
constexpr int hoisted_inside_a_function() {
  const int *p = do [k = 5] { do_return &k; }; // expected-warning {{temporary whose address is used as value of local variable 'p' will be destroyed at the end of the full-expression}}
  (void)p;
  return 1;
}
static_assert(hoisted_inside_a_function() == 1);
