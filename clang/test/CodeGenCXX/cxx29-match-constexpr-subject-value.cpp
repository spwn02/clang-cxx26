// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -include-pch %t -emit-llvm -o - -x c++ /dev/null | FileCheck %s

// The subject of a match constexpr has the value that selected the arm, also
// if a function of the subject has another one at run time.

constexpr bool ce() {
  if consteval {
    return true;
  } else {
    return false;
  }
}
extern const int a = 7, b = 8;
constexpr const int &pick() { return ce() ? a : b; }

// CHECK-LABEL: define {{.*}}@_Z5valuev(
// CHECK-NOT: call {{.*}}@_Z2cev
// CHECK: store i32 7,
// CHECK: }
int value() {
  return match constexpr (ce() ? 7 : 8) -> int {
    case 7 => 7;
    case int m => m + 100;
  };
}

// CHECK-LABEL: define {{.*}}@_Z7bindingv(
// CHECK-NOT: call {{.*}}@_Z2cev
// CHECK: store i32 7,
// CHECK: }
int binding() {
  return match constexpr (ce() ? 7 : 8) -> int {
    case 9 => 9;
    case int m => m + 100;
  };
}

// CHECK-LABEL: define {{.*}}@_Z7productv(
// CHECK-NOT: call {{.*}}@_Z2cev
// CHECK: }
int product() {
  return match constexpr (ce() ? 7 : 8, 3) -> int {
    case [7, int k] => k;
    case _ => 100;
  };
}

// CHECK-LABEL: define {{.*}}@_Z9referencev(
// CHECK-NOT: call {{.*}}@_Z4pickv
// CHECK: }
const int *reference() {
  return match constexpr (pick()) -> const int * {
    case 7 => nullptr;
    case const int &m => &m;
  };
}

// The subject refers to a temporary.
struct Q { int x, y; };
constexpr Q q() { return ce() ? Q{0, 1} : Q{0, 2}; }
struct BF { int b : 4; };
constexpr BF bf() { return ce() ? BF{1} : BF{2}; }

// CHECK-LABEL: define {{.*}}@_Z9temporaryv(
// CHECK-NOT: call {{.*}}@_Z1qv
// CHECK: }
int temporary() {
  return match constexpr (q().y) -> int {
    case 1 => 11;
    case _ => 22;
  };
}
struct Outer { Q q; };
constexpr Outer outer() { return {q()}; }
// CHECK-LABEL: define {{.*}}@_Z18class_in_temporaryv(
// CHECK-NOT: call {{.*}}@_Z5outerv
// CHECK: }
int class_in_temporary() {
  return match constexpr (outer().q) -> int {
    case [0, 2] => 22;
    case Q m => m.y;
  };
}
// CHECK-LABEL: define {{.*}}@_Z8bitfieldv(
// CHECK-NOT: call {{.*}}@_Z2bfv
// CHECK: }
int bitfield() {
  return match constexpr (bf().b) -> int {
    case 2 => 2;
    case int m => m;
  };
}
// CHECK-LABEL: define {{.*}}@_Z5localv(
// CHECK: store ptr %z, ptr %ref.tmp,
// CHECK: }
int local() {
  int z = 0;
  constexpr int *p = &z;
  match constexpr (ce() ? p : nullptr) {
    case int *r => *r = 7;
  }
  return z;
}

// CHECK-LABEL: define {{.*}}@_Z15local_referencev(
// CHECK: %[[Y:.*]] = getelementptr inbounds i8, ptr %u, i64 4
// CHECK: store ptr %[[Y]], ptr %r,
// CHECK: }
const int *local_reference() {
  constexpr Q u{1, 2}, w{3, 4};
  return match constexpr ((ce() ? u : w).y) -> const int * {
    case const int &r => &r;
  };
}

// CHECK-LABEL: define {{.*}}@_Z11local_valuev(
// CHECK: store i32 11, ptr %match.select.result
// CHECK-NOT: store i32 22
// CHECK: }
int local_value() {
  constexpr Q u{1, 2}, w{3, 4};
  return match constexpr ((ce() ? u : w).y) -> int {
    case 2 => 11;
    case _ => 22;
  };
}

template <class T> T templ() {
  return match constexpr (ce() ? T(7) : T(8)) -> T {
    case 7 => 7;
    case T m => m + 100;
  };
}
// CHECK-LABEL: define {{.*}}@_Z9templatedv(
int templated() { return templ<int>(); }
// CHECK-LABEL: define {{.*}}@_Z5templIiET_v(
// CHECK-NOT: call {{.*}}@_Z2cev
// CHECK: store i32 7,
// CHECK: }

// The local objects of the function that encloses a lambda: ones that it does
// not odr-use, and ones that it captures.
// CHECK-LABEL: define {{.*}}@"_ZZ9in_lambdavENK3$_0clEv"(
// CHECK: store i32 11, ptr %match.select.result
// CHECK-NOT: store i32 22
// CHECK: }
// CHECK-LABEL: define {{.*}}@"_ZZ9in_lambdavENK3$_1clEv"(
// CHECK: %[[THIS:.*]] = load ptr, ptr %this.addr
// CHECK: %[[U:.*]] = getelementptr inbounds nuw %{{.*}}, ptr %[[THIS]], i32 0, i32 0
// CHECK: load ptr, ptr %[[U]]
// CHECK: }
int in_lambda() {
  constexpr Q u{1, 2}, w{3, 4};
  auto value = [] {
    return match constexpr ((ce() ? u : w).y) -> int {
      case 2 => 11;
      case _ => 22;
    };
  };
  auto reference = [&] {
    return match constexpr ((ce() ? u : w).y) -> const int * {
      case const int &r => &r;
    };
  };
  return value() + *reference();
}
