// The body of an expansion statement that is no compound-statement is an error by
// default, but one that code generation does not stop for, as it can be disabled.
// So it must not make the statement, and the function that is instantiated from
// it, invalid: that emitted a call of something that has no function type.

// RUN: not %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o /dev/null %s 2>&1 | FileCheck %s --check-prefix=ERR --implicit-check-not=error:
// RUN: not %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o /dev/null %s 2>&1 | FileCheck %s --check-prefix=ERR --implicit-check-not=error:
// RUN: not %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-obj -o /dev/null %s 2>&1 | FileCheck %s --check-prefix=ERR --implicit-check-not=error:
// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -Wno-error=expansion-stmt-non-compound-body -emit-llvm -o - %s 2>/dev/null | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -Wno-expansion-stmt-non-compound-body -Werror -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -DBODY_BEGIN={ -DBODY_END=} -Werror -emit-llvm -o - %s | FileCheck %s

#ifndef BODY_BEGIN
#define BODY_BEGIN
#define BODY_END
#endif

template <int> struct Member {
  static constexpr int f() {
    constexpr int values[] = {1};
    template for (constexpr int i : values)
      BODY_BEGIN return i; BODY_END
    return 0;
  }
};
// ERR: [[#@LINE-4]]:{{[0-9]+}}: error: body of an expansion statement should be a compound-statement
// CHECK-LABEL: define {{.*}}i32 @_Z6memberv(
// CHECK: call {{.*}}i32 @_ZN6MemberILi0EE1fEv()
int member() { return Member<0>::f(); }

template <int N> struct DependentRange {
  static constexpr int f() {
    constexpr int values[] = {N, N + 1};
    int sum = 0;
    template for (constexpr int i : values)
      BODY_BEGIN sum += i; BODY_END
    return sum;
  }
};
// ERR: [[#@LINE-4]]:{{[0-9]+}}: error: body of an expansion statement should be a compound-statement
// CHECK-LABEL: define {{.*}}i32 @_Z14dependentRangev(
// CHECK: call {{.*}}i32 @_ZN14DependentRangeILi3EE1fEv()
int dependentRange() { return DependentRange<3>::f(); }

template <class T> constexpr T functionTemplate(T t) {
  template for (auto i : {1, 2})
    BODY_BEGIN t += i; BODY_END
  return t;
}
// ERR: [[#@LINE-3]]:{{[0-9]+}}: error: body of an expansion statement should be a compound-statement
// CHECK-LABEL: define {{.*}}i32 @_Z20callFunctionTemplatev(
// CHECK: call {{.*}}i32 @_Z16functionTemplateIiET_S0_(i32 noundef 1)
int callFunctionTemplate() { return functionTemplate(1); }

constexpr int notATemplate(int t) {
  template for (auto i : {1, 2})
    BODY_BEGIN t += i; BODY_END
  return t;
}
// ERR: [[#@LINE-3]]:{{[0-9]+}}: error: body of an expansion statement should be a compound-statement
// CHECK-LABEL: define {{.*}}i32 @_Z16callNotATemplatev(
// CHECK: call {{.*}}i32 @_Z12notATemplatei(i32 noundef 1)
int callNotATemplate() { return notATemplate(1); }

template <int N> struct Nested {
  static constexpr int f() {
    int sum = 0;
    template for (auto i : {N, 2})
      BODY_BEGIN template for (auto j : {3, 4})
        BODY_BEGIN sum += i * j; BODY_END BODY_END
    return sum;
  }
};
// ERR: [[#@LINE-5]]:{{[0-9]+}}: error: body of an expansion statement should be a compound-statement
// ERR: [[#@LINE-5]]:{{[0-9]+}}: error: body of an expansion statement should be a compound-statement
// CHECK-LABEL: define {{.*}}i32 @_Z6nestedv(
// CHECK: call {{.*}}i32 @_ZN6NestedILi1EE1fEv()
int nested() { return Nested<1>::f(); }
