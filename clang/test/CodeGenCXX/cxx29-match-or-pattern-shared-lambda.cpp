// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -include-pch %t -emit-llvm -o - -x c++ /dev/null | FileCheck %s

// The copies of a handler share the body of its lambda: the body reads what the
// lambda captured, not the initializer of the variable of one copy.

struct G { int x; };
constexpr G g1{1}, g3{3};

// CHECK-LABEL: define {{.*}}@"_ZZ8floatingvENK3$_0clEv"(
// CHECK: %[[FIELD:.*]] = getelementptr inbounds nuw %class.anon
// CHECK: %[[REF:.*]] = load ptr, ptr %[[FIELD]]
// CHECK: %[[VALUE:.*]] = load double, ptr %[[REF]]
// CHECK: ret double %[[VALUE]]
double floating() {
  return match (1.5, 2, 2.5) {
    case [const auto m, 1, _] || [_, 2, const auto m] => [&] { return m; }();
    case _ => 0.0;
  };
}

// CHECK-LABEL: define {{.*}}@"_ZZ7pointervENK3$_0clEv"(
// CHECK-NOT: @_ZL2g1
// CHECK: ret i32
int pointer() {
  return match (&g1, 2, &g3) {
    case [const auto m, 1, _] || [_, 2, const auto m] => [&] { return m->x; }();
    case _ => 0;
  };
}
