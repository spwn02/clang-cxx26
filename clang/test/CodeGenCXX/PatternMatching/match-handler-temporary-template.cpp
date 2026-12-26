// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++2d -O0 -emit-llvm %s -o - | FileCheck %s

// A handler of a match that copies a member of a temporary into the result
// reads the member before the temporary is destroyed, in a template as well as
// outside of one. In a template the handler was a full-expression of its own,
// so the temporary was destroyed first and the copy read a destroyed member.
// The run of the program is in match-handler-temporary-template-run.cpp.

struct M {
  int v;
  M(int);
  M(const M &);
  M(M &&);
};
struct H {
  M m;
  H(int);
  ~H();
};

M plain(int x) { return match (x) { case _ => H{x + 4}.m; }; }
template <class T> M tmpl(int x) { return match (x) { case _ => H{x + 4}.m; }; }
template <class T> M tmpl_cases(int x) {
  return match (x) { case 0 => H{x + 4}.m; case _ => H{x + 5}.m; };
}
M use(int x) { return tmpl<int>(x); }
M use_cases(int x) { return tmpl_cases<int>(x); }

// The copy of the member comes before the destructor of the temporary, as it
// does outside of a template.
// CHECK-LABEL: define {{.*}} @_Z5plaini(
// CHECK: call void @_ZN1MC1EOS_(
// CHECK: call void @_ZN1HD1Ev(
// CHECK-LABEL: define {{.*}} @_Z4tmplIiE1Mi(
// CHECK: call void @_ZN1MC1EOS_(
// CHECK: call void @_ZN1HD1Ev(
// CHECK-LABEL: define {{.*}} @_Z10tmpl_casesIiE1Mi(
// CHECK: call void @_ZN1MC1EOS_(
// CHECK: call void @_ZN1HD1Ev(
// CHECK: call void @_ZN1MC1EOS_(
// CHECK: call void @_ZN1HD1Ev(
