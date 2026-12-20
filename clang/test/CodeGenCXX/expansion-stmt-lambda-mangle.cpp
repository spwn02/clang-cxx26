// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-pc-windows-msvc -emit-llvm -o /dev/null %s

// A lambda in the body of an expansion statement (template for) belongs to the
// enclosing function: the expansion statement is not a named entity.
//
// In a constant-evaluated context (a consteval function, a static_assert) the
// lambda of the still-unexpanded body of an expansion statement in a template
// was deemed non-dependent. Its closure type then reached templates
// instantiated from that body: mangling it asserted (cast<NamedDecl> on the
// expansion statement), and where nothing was mangled the expansion saw two
// closure types for one lambda ("no viable conversion from '(lambda)' to
// '(lambda)'").

template <class F> inline const bool w = true;
template <class F> const void *addr(F) { return &w<F>; }

struct P { int a; long b; };

template <class T> struct All {
  T children{};
  int check() const {
    const void *seen[2];
    int i = 0;
    template for (const auto &x : children) {
      seen[i++] = addr([&] { return x; });
    }
    return seen[0] != seen[1];
  }
};

int use() { return All<P>{}.check(); }

// Each expansion has its own closure type, mangled as a local entity of check.
// CHECK-DAG: @_Z1wIZNK3AllI1PE5checkEvEUlvE_E =
// CHECK-DAG: @_Z1wIZNK3AllI1PE5checkEvEUlvE0_E =

// The non-template form, which already worked, mangles the same way.
void f() {
  P p{};
  template for (auto x : p) { (void)addr([&] { return x; }); }
}
// CHECK-DAG: @_Z1wIZ1fvEUlvE_E =
// CHECK-DAG: @_Z1wIZ1fvEUlvE0_E =

template <class F> constexpr bool use(F) { return w<F>; }

template <class T> struct Cons {
  T children{};
  consteval bool check() const {
    template for (const auto &x : children) {
      if (!use([&] { return x; }))
        return false;
    }
    return true;
  }
  bool assertInBody() const {
    template for (const auto &x : children) {
      static_assert(use([] { return 1; }));
      (void)x;
    }
    return true;
  }
};

static_assert(Cons<P>{}.check());
bool b = Cons<P>{}.assertInBody();
// CHECK-DAG: @b = global i8 0
