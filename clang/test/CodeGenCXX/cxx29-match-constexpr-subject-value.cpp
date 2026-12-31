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
