// A splice used as a nested name specifier in the signature of a function
// template. The Itanium ABI has no encoding for it; PROVISIONALLY it is mangled
// like the splice of a type, RT <expression> E (#508). Before, it was left out
// of the mangled name, so two different splices mangled alike.
// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

struct P { static constexpr int v = 1; static constexpr int w = 2; };
template <int> struct Q { static constexpr int n = 3; };

template <decltype(^^int) R> auto g() -> decltype([:R:]::v) { return 0; }
template <decltype(^^int) R> auto h() -> decltype([:R:]::w) { return 0; }
template <decltype(^^int) R> auto k() -> decltype(template [:R:]<1>::n) { return 0; }

void use() { g<^^P>(); h<^^P>(); k<^^Q>(); }

// The splice is part of the name (v and w differ only after it).
// CHECK: define {{.*}}@_Z1gI{{.*}}srRT{{.*}}E{{.*}}1vE
// CHECK: define {{.*}}@_Z1hI{{.*}}srRT{{.*}}E{{.*}}1wE
// CHECK: define {{.*}}@_Z1kI{{.*}}srRT{{.*}}EI
