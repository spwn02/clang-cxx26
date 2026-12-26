// RUN: %clang_cc1 -std=c++26 -fsyntax-only -Wno-unused-value -Wno-vexing-parse -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wno-unused-value -Wno-vexing-parse -verify %s

// expected-no-diagnostics

// A match selection is recognized by the name `match` that begins it, and the
// recognition does not look the name up as the declaration of a type or of an
// entity does. A type, a function, a function object, a variable, a lambda or a
// member that is named `match` is what it names, in every place an expression
// is parsed (after a comma, as a template argument, in sizeof, in alignas, as
// a statement, in the condition and the init-statement of a statement), in
// C++26 and in C++29.

namespace T1 {
  struct match { match() = default; constexpr match(int v) : v(v) {} int v = 0; int m() const { return v; } };
  int a = (0, match(2)).v;
  int b = (match(1), 3);
  int c = sizeof match(8);
  int d = sizeof(match);
  alignas(match) char e[4];
  template <class X> struct S {};
  S<match> s1;
  S<match*> s2;
  void f(int p) {
    match x;
    match (y);
    match *z = nullptr;
    match &w = x;
    match q(3);
    match r{4};
    (void)(p, match(2));
    p = 1, match(2);
    for (match i(1); p < 2; p++, match(3)) {}
    if (match v(1); v.v) {}
    int n = (1, 2, match(5)).v;
    auto t = match(6);
    (void)t.m();
  }
}
namespace T2 {
  constexpr int match(int v) { return v; }
  int a = (0, match(2));
  int b = (match(1), 3);
  int c = sizeof match(8);
  template <int N> struct S {};
  S<match(3)> s1;
  S<match(4) + 1> s2;
  alignas(match(8)) char e[8];
  void f(int p) {
    (void)(p, match(2));
    p = 1, match(2);
    for (int i = 0; i < 2; i++, match(3)) {}
    int n = (1, 2, match(5));
    int m = match(match(2));
    if (match(1)) {}
    switch (match(2)) { default: break; }
  }
}
namespace T3 {
  struct F { constexpr int operator()(int v) const { return v; } };
  constexpr F match;
  int a = (0, match(2));
  int c = sizeof match(8);
  template <int N> struct S {};
  S<match(3)> s1;
  alignas(match(8)) char e[8];
  void f(int p) {
    (void)(p, match(2));
    p = 1, match(2);
    int n = (1, 2, match(5));
  }
}
namespace T4 {
  template <class T> constexpr T match(T v) { return v; }
  int a = (0, match<int>(2));
  int b = (0, match(2));
  template <int N> struct S {};
  S<match<int>(3)> s1;
  S<match(4)> s2;
  int c = sizeof match(8);
  template <class U> void g(U u) { (void)(0, match(u)); (void)(0, match<U>(u)); }
}
namespace T5 {
  int match = 3;
  int a = (0, match);
  int b = (match, 3);
  int c = sizeof match;
  template <int N> struct S {};
  void f() {
    int n = (1, match);
    match = 4, match;
    (void)(match + 1, match);
  }
}
namespace T6 {
  // a lambda named match, and a member named match
  auto match = [](int v) { return v; };
  int a = (0, match(2));
  struct M { int match(int v) { return v; } int g() { return (0, match(2)); } int h() { return sizeof match(3); } };
}
namespace T7 {
  // declarations that start with a name that is not declared
  void f(int p) {
    int match = 1;
    (void)(p, match);
    {
      struct match {};
      match m; (void)m;
    }
  }
}

// ---- every kind of entity named match, in every kind of context ----------------

// A type or a class template named `match` begins a declaration whenever the
// parentheses after it hold a declarator, as it does without the name being
// looked up as a selection: `match (x) {1}` declares x, in the init-statement of
// a for statement, in the condition or the init-statement of if, while and
// switch, as a statement and in a template. The callable entities are called.

template <auto> struct Arg {};
template <class> struct TArg {};

#define DECL_STATEMENTS \
  { for (match (x) {1}; ; ) { (void)x; break; } } \
  { for (match (x) {}; false; ) { (void)x; } } \
  { int a[2] = {}; for (match (x) {1}; int e : a) { (void)x; (void)e; } } \
  { switch (match (x) {1}) { default: (void)x; break; } } \
  { switch (match (x) {1}; 1) { default: (void)x; break; } } \
  { if (match (x) {1}; true) { (void)x; } } \
  { match (x) {1}; (void)x; } \
  { auto lam = [] { match (x) {1}; (void)x; }; (void)lam; }

#define DECL_PLAIN_STATEMENTS \
  { for (match (*p) {nullptr}; ; ) { (void)p; break; } } \
  { match (*p) {nullptr}; (void)p; } \
  { struct Holder { match (m) {1}; }; (void)sizeof(Holder); }

#define COND_STATEMENTS \
  { if (match (x) {1}) { (void)x; } } \
  { while (match (x) {1}) { (void)x; break; } } \
  { for (; match (x) {1}; ) { break; } } \
  { if (match (x) {1}; match (y) {1}) { (void)y; } else { (void)x; } }

#define USE_STATEMENTS(T) \
  { auto c = (T*)nullptr; (void)c; } \
  { auto c = static_cast<T*>(nullptr); (void)c; } \
  { auto* n = new T{1}; delete n; } \
  { TArg<T> t; (void)t; } \
  { void def(T d = T{1}); } \
  { auto fc = T{1}; (void)fc; } \
  { auto fc = T(); (void)fc; } \
  { constexpr auto sz = sizeof(T); (void)sz; } \
  { constexpr auto sz = sizeof T{1}; (void)sz; } \
  { alignas(T) char al[sizeof(T)]; (void)al; } \
  { auto r = []() -> T { return T{1}; }; (void)r; } \
  { (void)(0, T{1}); } \
  { for (int i = 0; i < 1; ++i, (void)T{1}) {} } \
  { int c = (0, (int)sizeof(T)); (void)c; }

#define CALL_STATEMENTS \
  { for (match (2); ; ) { break; } } \
  { for (int i = 0; i < 1; ++i, match (2)) {} } \
  { if (match (1)) {} } \
  { if (match (1); true) {} } \
  { while (match (1)) { break; } } \
  { switch (match (1)) { default: break; } } \
  { switch (match (1); 1) { default: break; } } \
  { match (1); } \
  { (void)(0, match (1)); } \
  { int c = (0, match (1)); (void)c; } \
  { int c = static_cast<int>(match (1)); (void)c; } \
  { constexpr auto sz = sizeof match (1); (void)sz; }

#define CALL_FREE_STATEMENTS \
  { void def(int d = match (2)); } \
  { auto r = [] { return match (2); }; (void)r; }

#define CALL_CONST_STATEMENTS \
  { alignas(match (4)) char al[4]; (void)al; } \
  { Arg<match (3)> t; (void)t; } \
  { int arr[match (2)]; (void)arr; } \
  { constexpr int c = (0, match (3)); (void)c; }

namespace K_typedef {
typedef int match;
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_typedef

namespace K_using_alias {
using match = int;
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_using_alias

namespace K_enumeration {
enum match : int { A0 };
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_enumeration

namespace K_scoped_enumeration {
enum class match : int { A0 };
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_scoped_enumeration

namespace K_struct_type {
struct match { int v; operator int() const { return v; } };
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_struct_type

namespace K_class_type {
class match { public: int v; operator int() const { return v; } };
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_class_type

namespace K_union_type {
union match { int v; operator int() const { return v; } };
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_union_type

namespace K_class_template {
template <class T = int> struct match { T v; operator int() const { return v; } };
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match<>) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match<>) }
} // namespace K_class_template

namespace K_typedef_of_struct {
typedef struct match { int v; operator int() const { return v; } } match;
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_typedef_of_struct

namespace K_using_declaration {
namespace N { struct match { int v; operator int() const { return v; } }; } using N::match;
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_using_declaration

namespace K_using_directive {
namespace N { struct match { int v; operator int() const { return v; } }; } using namespace N;
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_using_directive

namespace K_using_declaration_template {
namespace N { template <class T = int> struct match { T v; operator int() const { return v; } }; } using N::match;
void decl_contexts(int *p) { (void)p; DECL_STATEMENTS }
void cond_contexts() { COND_STATEMENTS }
void use_contexts() { USE_STATEMENTS(match<>) }
template <class U> void template_contexts(U *u) { (void)u; int *p = nullptr; (void)p; DECL_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match<>) }
} // namespace K_using_declaration_template

namespace K_member_type {
struct Outer {
  using match = int;
  void decl_contexts(int *p) { DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
};
template <class T> struct DependentOuter {
  using match = T;
  void decl_contexts(T *p) { DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
};
} // namespace K_member_type

namespace K_local_type {
void local_struct(int *p) { struct match { int v; operator int() const { return v; } }; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
void local_alias(int *p) { using match = int; DECL_STATEMENTS DECL_PLAIN_STATEMENTS COND_STATEMENTS USE_STATEMENTS(match) }
template <class match> void type_parameter(match *p) { DECL_STATEMENTS DECL_PLAIN_STATEMENTS USE_STATEMENTS(match) }
} // namespace K_local_type

namespace K_function {
constexpr int match(int v) { return v; }
void call_contexts() { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
template <class U> void template_contexts(U) { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
} // namespace K_function

namespace K_overloaded_function {
constexpr int match(int v) { return v; } constexpr int match(int a, int) { return a; }
void call_contexts() { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
template <class U> void template_contexts(U) { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
} // namespace K_overloaded_function

namespace K_function_template {
template <class T> constexpr T match(T v) { return v; }
void call_contexts() { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
template <class U> void template_contexts(U) { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
} // namespace K_function_template

namespace K_function_object {
struct F { constexpr int operator()(int v) const { return v; } }; constexpr F match;
void call_contexts() { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
template <class U> void template_contexts(U) { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
} // namespace K_function_object

namespace K_lambda {
constexpr auto match = [](int v) { return v; };
void call_contexts() { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
template <class U> void template_contexts(U) { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
} // namespace K_lambda

namespace K_function_pointer {
constexpr int target(int v) { return v; } constexpr int (*match)(int) = &target;
void call_contexts() { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
template <class U> void template_contexts(U) { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
} // namespace K_function_pointer

namespace K_function_via_using {
namespace N { constexpr int match(int v) { return v; } } using N::match;
void call_contexts() { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
template <class U> void template_contexts(U) { CALL_STATEMENTS CALL_FREE_STATEMENTS CALL_CONST_STATEMENTS }
} // namespace K_function_via_using

namespace K_member_function {
struct O {
  constexpr int match(int v) const { return v; }
  void call_contexts() const { CALL_STATEMENTS }
};
template <class T> struct DependentO {
  constexpr T match(T v) const { return v; }
  void call_contexts() const { CALL_STATEMENTS }
};
} // namespace K_member_function

namespace K_variable {
struct F { int operator()(int v) const { return v; } };
F match;
int outside() {
  int r = 0;
  { for (match (2); ; ) { break; } }
  { if (match (1)) { r = 1; } }
  { while (match (1)) { break; } }
  { switch (match (1)) { default: break; } }
  { (void)(0, match (1)); }
  return r;
}
} // namespace K_variable


// ---- the declarations that a selection in the same position would hide ---------

namespace Declarations {
struct match { int v; explicit operator bool() const { return v != 0; } };
int in_for() { for (match (x) {1}; ; ) { return x.v; } }
int in_if_condition() { if (match (x) {1}) return x.v; return 0; }
int in_if_init() { if (match (x) {1}; x.v == 1) return x.v; return 0; }
int in_while() { while (match (x) {1}) return x.v; return 0; }
int in_switch() { switch (match (x) {1}; x.v) { case 1: return x.v; default: break; } return 0; }
int in_statement() { match (x) {1}; return x.v; }
int through_pointer(int *q) { for (match (*p) {nullptr}; ; ) { return p == nullptr; } return *q; }
int empty_braces() { if (match (x) {}) {} else return x.v; return 1; }
}
namespace TemplateDeclarations {
template <class T> struct match { T v; };
int in_for() { for (match (x) {1}; ; ) { return x.v; } }
int in_statement() { match (x) {1}; return x.v; }
int in_if_init() { if (match (x) {1}; x.v == 1) return x.v; return 0; }
template <class U> int dependent(U u) { for (match (x) {u}; ; ) { return x.v; } }
int instantiated() { return dependent(1); }
}

