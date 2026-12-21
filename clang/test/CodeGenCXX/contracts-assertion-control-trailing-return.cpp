// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=ignore -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,IGNORE
// RUN: %clang_cc1 -std=c++29 -fcontract-evaluation-semantic=ignore -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,IGNORE
// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=enforce -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,ENFORCE
// RUN: %clang_cc1 -std=c++29 -fcontract-evaluation-semantic=enforce -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,ENFORCE

// The assertion-control specifier after a trailing return type (#600) is
// evaluated with the enforce semantic (3) whatever -fcontract-evaluation-semantic
// says, like the one after an ordinary declarator; the plain specifier follows
// the option (ignored: no check at all).

namespace std::contracts::controls {
inline namespace __p4451 {
struct __enforced_t {};
inline constexpr __enforced_t enforced{};
}
}

auto controlled_pre(int x) -> int pre<std::contracts::controls::enforced>(x > 0) { return x; }
auto controlled_post(int x) -> int post<std::contracts::controls::enforced>(r : r > 0) { return x; }
auto plain_pre(int x) -> int pre(x > 0) { return x; }
auto plain_then_controlled(int x) -> int pre(x > 0) post<std::contracts::controls::enforced>(r : r > 0) { return x; }

struct S {
  bool ok = true;
  auto defined_member() const -> int pre<std::contracts::controls::enforced>(ok) { return 1; }
  auto plain_member() const -> int pre(ok) { return 1; }
};

template <class T> struct TS {
  bool ok = true;
  T value{};
  auto get() const -> T pre<std::contracts::controls::enforced>(ok) { return value; }
};
int use_members(S s, TS<int> t) { return s.defined_member() + s.plain_member() + t.get(); }

auto lambda_user() {
  auto controlled = [](int x) -> int pre<std::contracts::controls::enforced>(x > 0) { return x; };
  return controlled(1);
}

// CHECK-LABEL: define{{.*}} @_Z14controlled_prei(
// CHECK: call void @__handle_contract_violation_v3(i32{{.*}} 3,
// CHECK-LABEL: define{{.*}} @_Z15controlled_posti(
// CHECK: call void @__handle_contract_violation_v3(i32{{.*}} 3,
// CHECK-LABEL: define{{.*}} @_Z9plain_prei(
// IGNORE-NOT: call void @__handle_contract_violation_v3
// ENFORCE: call void @__handle_contract_violation_v3(i32{{.*}} 3,
// CHECK-LABEL: define{{.*}} @_Z21plain_then_controlledi(
// IGNORE-NOT: call void @__handle_contract_violation_v3
// CHECK: call void @__handle_contract_violation_v3(i32{{.*}} 3,
// CHECK-LABEL: define{{.*}} @_ZNK1S14defined_memberEv(
// CHECK: call void @__handle_contract_violation_v3(i32{{.*}} 3,
// CHECK-LABEL: define{{.*}} @_ZNK1S12plain_memberEv(
// IGNORE-NOT: call void @__handle_contract_violation_v3
// ENFORCE: call void @__handle_contract_violation_v3(i32{{.*}} 3,
// CHECK-LABEL: define{{.*}} @_ZNK2TSIiE3getEv(
// CHECK: call void @__handle_contract_violation_v3(i32{{.*}} 3,
// CHECK-LABEL: define internal{{.*}} @"_ZZ11lambda_uservENK{{.*}}clEi"(
// CHECK: call void @__handle_contract_violation_v3(i32{{.*}} 3,
