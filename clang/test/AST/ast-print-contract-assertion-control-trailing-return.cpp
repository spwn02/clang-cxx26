// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=enforce -ast-print %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -fcontract-evaluation-semantic=enforce -ast-print %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=enforce -ast-dump %s | FileCheck %s --check-prefix=DUMP
// RUN: %clang_cc1 -std=c++29 -fcontract-evaluation-semantic=enforce -ast-dump %s | FileCheck %s --check-prefix=DUMP

// The assertion-control specifier after a trailing return type is kept in the
// AST and printed back (#600).

namespace std::contracts::controls {
inline namespace __p4451 {
struct __enforced_t {};
inline constexpr __enforced_t enforced{};
}
}

namespace controls = std::contracts::controls;

auto free_pre(int x) -> int pre<std::contracts::controls::enforced>(x > 0) { return x; }
auto free_post(int x) -> int post<std::contracts::controls::enforced>(r : r > 0) { return x; }
auto free_mixed(int x) -> int pre(x > 0) post<controls::enforced>(r : r > 0) { return x; }
auto free_attribute(int x) -> int pre<controls::enforced> [[]] (x > 0) { return x; }

struct S {
  bool ok = true;
  auto member_pre() const -> int pre<controls::enforced>(ok) { return 1; }
  auto member_post() const -> int post<controls::enforced>(r : r > 0) { return 1; }
  auto member_mixed(int x) const -> int pre<controls::enforced>(x > 0) post(r : ok) { return x; }
  auto declared(int x) const -> int pre<controls::enforced>(x > 0);
};
auto S::declared(int x) const -> int pre<controls::enforced>(x > 0) { return x; }

template <class T> struct TS {
  bool ok = true;
  T value{};
  auto get() const -> T pre<controls::enforced>(ok) { return value; }
  auto out() const -> T post<controls::enforced>(r : ok);
};
template <class T> auto TS<T>::out() const -> T post<controls::enforced>(r : ok) { return value; }
template <class T> auto function_template(T x) -> T pre<controls::enforced>(x > 0) { return x; }

void lambdas() {
  auto l = [](int x) -> int pre<controls::enforced>(x > 0) post<controls::enforced>(r : r > 0) { return x; };
}

// CHECK: auto free_pre(int x) -> int pre<std::contracts::controls::enforced>(x > 0) {
// CHECK: auto free_post(int x) -> int post<std::contracts::controls::enforced>(r: r > 0) {
// CHECK: auto free_mixed(int x) -> int pre(x > 0) post<std::contracts::controls::enforced>(r: r > 0) {
// CHECK: auto free_attribute(int x) -> int pre<std::contracts::controls::enforced>(x > 0) {
// CHECK: auto member_pre() const -> int pre<std::contracts::controls::enforced>(this->ok) {
// CHECK: auto member_post() const -> int post<std::contracts::controls::enforced>(r: r > 0) {
// CHECK: auto member_mixed(int x) const -> int pre<std::contracts::controls::enforced>(x > 0) post(r: this->ok) {
// CHECK: auto declared(int x) const -> int pre<std::contracts::controls::enforced>(x > 0);
// CHECK: auto S::declared(int x) const -> int pre<std::contracts::controls::enforced>(x > 0) {
// CHECK: auto get() const -> T pre<std::contracts::controls::enforced>(this->ok) {
// CHECK: auto out() const -> T post<std::contracts::controls::enforced>(r: this->ok);
// CHECK: auto TS<T>::out() const -> T post<std::contracts::controls::enforced>(r: this->ok) {
// CHECK: auto function_template(T x) -> T pre<std::contracts::controls::enforced>(x > 0) {

// Each specifier records the control as a DeclRefExpr to 'enforced'.
// DUMP-LABEL: FunctionDecl {{.*}} free_pre
// DUMP: ContractStmt{{.*}} pre <std::contracts::controls::enforced>
// DUMP-LABEL: FunctionDecl {{.*}} free_post
// DUMP: ContractStmt{{.*}} post <std::contracts::controls::enforced>
// DUMP-LABEL: FunctionDecl {{.*}} free_mixed
// DUMP: ContractStmt{{.*}} pre
// DUMP-NOT: <std::contracts::controls::enforced>
// DUMP: ContractStmt{{.*}} post <std::contracts::controls::enforced>
// DUMP-LABEL: CXXMethodDecl {{.*}} member_pre
// DUMP: ContractStmt{{.*}} pre <std::contracts::controls::enforced>
// DUMP-LABEL: CXXMethodDecl {{.*}} member_post
// DUMP: ContractStmt{{.*}} post <std::contracts::controls::enforced>
// DUMP-LABEL: LambdaExpr
// DUMP: ContractStmt{{.*}} pre <std::contracts::controls::enforced>
// DUMP: ContractStmt{{.*}} post <std::contracts::controls::enforced>
