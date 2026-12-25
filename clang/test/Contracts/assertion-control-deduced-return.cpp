// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=ignore -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -fcontract-evaluation-semantic=ignore -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=observe -emit-llvm -o - %s | FileCheck %s

// expected-no-diagnostics

// P4451R2 [dcl.contract.func]: a postcondition-specifier with an
// assertion-control-specifier and a result-name-introducer on a function whose
// return type is deduced. The contracts are rebuilt once the return type is
// known (Sema::RebuildContractsWithPlaceholderReturnType); the assertion-control
// id-expression must be rebuilt as an unevaluated operand, as the parser does,
// so that no odr-use candidate is left pending in the function body (this used
// to assert "Leftover expressions for odr-use checking").

namespace std::contracts::controls {
inline namespace __p4451 {
struct __enforced_t {};
inline constexpr __enforced_t enforced{};
}
}

auto deduced(const int x) post<std::contracts::controls::enforced>(r : r > x) {
  return x + 1;
}

decltype(auto) deduced_decltype_auto(const int x)
    post<std::contracts::controls::enforced>(r : r > x) {
  return x + 1;
}

auto lambda = [](int x) post<std::contracts::controls::enforced>(r : r > 0) {
  return x;
};

template <class T>
auto deduced_template(const T x)
    post<std::contracts::controls::enforced>(r : r > x) {
  return x + 1;
}

struct S {
  auto member(const int x) post<std::contracts::controls::enforced>(r : r > x) {
    return x + 1;
  }
};

int use(S s) { return deduced(1) + deduced_decltype_auto(1) + lambda(1) + deduced_template(1) + s.member(1); }

// The assertion stays terminating after the rebuild, also under ignore/observe.
// CHECK-LABEL: define{{.*}} @_Z7deducedi(
// CHECK: call void @__handle_contract_violation_v3(i32{{.*}} 3,
