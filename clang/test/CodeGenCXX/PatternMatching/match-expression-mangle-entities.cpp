// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -w -emit-llvm -o %t.ll %s
// RUN: grep -o '@_ZN1d[A-Za-z0-9_]*1[fg]I[A-Za-z0-9_]*' %t.ll | sort -u > %t.different
// RUN: grep -o '@_ZN1s[A-Za-z0-9_]*1[fg]I[A-Za-z0-9_]*' %t.ll | sort -u > %t.same
// RUN: count 184 < %t.different
// RUN: count 16 < %t.same
// RUN: sed 's/1gI/1fI/' %t.different | sort | uniq -d | count 0
// RUN: sed 's/1gI/1fI/' %t.same | sort -u | count 8

// The name of a function template whose signature holds a match or a
// do-expression is made of a hash of it. Two of them that mean different things
// have two names, or a program with both calls one for the other: what is named
// in the code is told by the scope that it is a member of ('A::X' is not
// 'B::X'), a type by all that it is made of, and the code by what is declared
// and stated in it.

#define PAIR(S, N, X, Y)                                                       \
  namespace S {                                                                \
  namespace N {                                                                \
  template <class T> auto f(T t) -> decltype(X);                               \
  template <class T> auto g(T t) -> decltype(Y);                               \
  void use() {                                                                 \
    f(1);                                                                      \
    g(1);                                                                      \
  }                                                                            \
  }                                                                            \
  }
// (The two of a pair are in parentheses: they can have commas.)
#define STRIP(...) __VA_ARGS__
// An expression, in a match and in a lambda in it.
#define EXPR(N, X, Y)                                                          \
  PAIR(d, N, (match (t) -> long { case _ => X + sizeof(T); }),                 \
       (match (t) -> long { case _ => Y + sizeof(T); }))                       \
  PAIR(d, N##_l,                                                               \
       (match (t) -> long { case _ => [] { return X + sizeof(T); }(); }),      \
       (match (t) -> long { case _ => [] { return Y + sizeof(T); }(); }))
#define TYPE(N, X, Y) EXPR(N, (Pack<STRIP X>::k), (Pack<STRIP Y>::k))
#define VALUE(N, X, Y) EXPR(N, (Value<X>::k), (Value<Y>::k))
// The body of a do-expression, and of a lambda.
#define CODE(N, X, Y)                                                          \
  PAIR(d, N, (do { STRIP X do_return sizeof(T); }),                            \
       (do { STRIP Y do_return sizeof(T); }))                                  \
  PAIR(d, N##_l,                                                               \
       (match (t) -> long { case _ => [] { STRIP X return sizeof(T); }(); }),  \
       (match (t) -> long { case _ => [] { STRIP Y return sizeof(T); }(); }))

template <class...> struct Pack { static constexpr int k = 1; };
template <auto> struct Value { static constexpr int k = 1; };
template <template <class> class> struct Template { static constexpr int k = 1; };
struct Aggregate { int a; const int *p = nullptr; int array[2] = {}; };
struct Two { int a, b; };
inline int x, y;
inline constexpr int array1[] = {1, 2}, array2[] = {3, 4};
#define SCOPE(N)                                                               \
  namespace N {                                                                \
  struct X { int m; struct In { int n; }; int f(); static int s(); };          \
  enum E { e };                                                                \
  template <class T> struct Tm { static constexpr int k = 1; };                \
  template <class T> constexpr int ft(T) { return 1; }                         \
  template <class T> inline constexpr int vt = 1;                              \
  template <class T> concept C = sizeof(T) > 1;                                \
  inline constexpr int v = 1;                                                  \
  constexpr int g(int) { return 1; }                                           \
  }
SCOPE(A)
SCOPE(B)

// The scope of what is named.
EXPR(size, (sizeof(A::X)), (sizeof(B::X)))
TYPE(nested, (A::X::In), (B::X::In))
TYPE(enumeration, (A::E), (B::E))
EXPR(enumerator, (A::e), (B::e))
EXPR(variable, (A::v), (B::v))
EXPR(function, (A::g(1)), (B::g(1)))
EXPR(function_template, (A::ft<int>(1)), (B::ft<int>(1)))
EXPR(variable_template, (A::vt<int>), (B::vt<int>))
EXPR(concept_id, (A::C<T>), (B::C<T>))
EXPR(constraint, (sizeof([](A::C auto q) { return q; }(1))),
     (sizeof([](B::C auto q) { return q; }(1))))
EXPR(template_template, (Template<A::Tm>::k), (Template<B::Tm>::k))
TYPE(member_pointer, (int A::X::*), (int B::X::*))
VALUE(member, (&A::X::m), (&B::X::m))
VALUE(member_function, (&A::X::f), (&B::X::f))
VALUE(static_member, (&A::X::s), (&B::X::s))
VALUE(address, (&A::g), (&B::g))

// The parts of a type.
TYPE(bit_int, (_BitInt(7)), (_BitInt(8)))
TYPE(variadic, (int (*)(T, ...)), (int (*)(T)))
TYPE(atomic, (_Atomic(T)), (_Atomic(T *)))
TYPE(transform, (__remove_cv(T)), (__remove_const(T)))
TYPE(noexcept_type, (void (*)(T) noexcept), (void (*)(T)))
TYPE(bound, (int[sizeof(T)]), (int[sizeof(T) + 1]))

// The values of template arguments, with their types.
VALUE(null, ((int *)nullptr), ((long *)nullptr))
VALUE(integer, (1), (1L))
VALUE(object, (Aggregate{1}), (Aggregate{2}))
VALUE(pointer_in_object, (Aggregate{1, &x}), (Aggregate{1, &y}))
VALUE(array_in_object, (Aggregate{1, nullptr, {1}}),
      (Aggregate{1, nullptr, {2}}))

// What a block declares and states.
CODE(expansion, (template for (auto q : {1, 2}) { (void)q; }),
     (template for (auto q : {1, 3}) { (void)q; }))
CODE(expansion_body, (template for (auto q : {1, 2}) { (void)q; }),
     (template for (auto q : {1, 2}) { (void)(q + 1); }))
CODE(expansion_object, (template for (auto q : Two{1, 2}) { (void)q; }),
     (template for (auto q : Two{1, 3}) { (void)q; }))
CODE(assertion, (static_assert(sizeof(T) > 0);),
     (static_assert(sizeof(T) > 1);))
CODE(message, (static_assert(sizeof(T) > 0, "a");),
     (static_assert(sizeof(T) > 0, "b");))
CODE(bindings, (auto [a, b] = Two{1, 2}; (void)a;),
     (auto [b, a] = Two{1, 2}; (void)a;))
CODE(bound_array, (auto [a, b] = array1;), (auto [a, b] = array2;))
CODE(directive, (using namespace A;), (using namespace B;))
CODE(declaration, (using A::v;), (using B::v;))
CODE(enum_declaration, (using enum A::E;), (using enum B::E;))
CODE(alias, (namespace N = A;), (namespace N = B;))
CODE(type_alias, (using Q = A::X;), (using Q = B::X;))
CODE(constexpr_if, (if constexpr (sizeof(T) > 1) {}), (if (sizeof(T) > 1) {}))
CODE(consteval_if, (if consteval {}), (if !consteval {}))
CODE(storage, (static int q = 1;), (int q = 1;))
CODE(constant, (constexpr int q = 1;), (const int q = 1;))
CODE(alignment, (alignas(8) int q = 1;), (alignas(16) int q = 1;))
CODE(assumption, ([[assume(sizeof(T) > 1)]];), ([[assume(sizeof(T) > 2)]];))
CODE(loop, (_Pragma("clang loop unroll_count(2)") while (false);),
     (_Pragma("clang loop unroll_count(4)") while (false);))

// What means the same has one name.
#define SAME(N, X, Y)                                                          \
  PAIR(s, N, (do { do_return X + sizeof(T); }),                                \
       (do { do_return Y + sizeof(T); }))                                      \
  PAIR(s, N##_l, (match (t) -> long { case _ => X + sizeof(T); }),             \
       (match (t) -> long { case _ => Y + sizeof(T); }))
using AX = A::X;
SAME(typedef_name, (sizeof(AX)), (sizeof(A::X)))
SAME(requires_parameter, (requires(T a) { a + a; }), (requires(T b) { b + b; }))
SAME(filler, (Value<Aggregate{1}>::k), (Value<Aggregate{1, nullptr}>::k))
SAME(const_parameter, (Pack<int(const int)>::k), (Pack<int(int)>::k))
