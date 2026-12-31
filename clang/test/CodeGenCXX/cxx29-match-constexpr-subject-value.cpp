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

// The subject is a part of a temporary, and the whole object has its value.
struct Array { int a[2]; };
constexpr Array array() { return {{ce() ? 3 : 4, 5}}; }
// CHECK-LABEL: define {{.*}}@_Z7elementv(
// CHECK-NOT: @_Z5arrayv
// CHECK: store [2 x i32] [i32 3, i32 5], ptr
// CHECK: }
int element() {
  return match constexpr (array().a[0]) -> int {
    case const int &m => (&m)[1];
  };
}
// CHECK-LABEL: define {{.*}}@_Z11whole_arrayv(
// CHECK-NOT: @_Z5arrayv
// CHECK: store [2 x i32] [i32 3, i32 5], ptr
// CHECK: }
int whole_array() {
  return match constexpr (array().a) -> int {
    case const int (&m)[2] => m[0];
  };
}
struct Base { int i; constexpr Base(int i) : i(i) {} };
struct Derived : Base { int w; constexpr Derived(int i) : Base(i), w(7) {} };
// CHECK-LABEL: define {{.*}}@_Z7derivedv(
// CHECK-NOT: @_ZN7DerivedC
// CHECK: store i32 3, ptr
// CHECK-NEXT: getelementptr
// CHECK-NEXT: store i32 7, ptr
// CHECK: store ptr %ref.tmp, ptr %m,
// CHECK: }
int derived() {
  return match constexpr (static_cast<const Base &>(Derived(ce() ? 3 : 4))) {
    case const Base &m => static_cast<const Derived &>(m).w;
  };
}

// A pointer to a temporary, and a class that is not trivially copyable.
constexpr const int *address(const int &i) { return &i; }
struct NonTrivial {
  int v;
  constexpr NonTrivial(int v) : v(v) {}
  constexpr NonTrivial(const NonTrivial &o) : v(o.v) {}
  constexpr ~NonTrivial() {}
};
constexpr const NonTrivial &same(const NonTrivial &n) { return n; }
// CHECK-LABEL: define {{.*}}@_Z17pointer_and_classv(
// CHECK-NOT: call {{.*}}@_Z{{[1-9N]}}
// CHECK: store i32 3, ptr
// CHECK-NOT: call {{.*}}@_Z{{[1-9N]}}
// CHECK: store i32 3, ptr
// CHECK-NOT: call {{.*}}@_Z{{[1-9N]}}
// CHECK: }
int pointer_and_class() {
  return match constexpr (address(ce() ? 3 : 4)) -> int {
    case const int *m => *m;
  } + match constexpr (same(NonTrivial(ce() ? 3 : 4))) -> int {
    case const NonTrivial &m => m.v;
  };
}

// An object of the thread, and a temporary that a local reference extends.
thread_local constexpr Q of_thread{1, 2};
constexpr const int &member(const Q &q) { return ce() ? q.y : q.x; }
// CHECK-LABEL: define {{.*}}@_Z6threadv(
// CHECK: call {{.*}} @llvm.threadlocal.address.p0(ptr {{.*}}@_ZL9of_thread)
// CHECK: }
const int *thread() {
  return match constexpr (member(of_thread)) -> const int * {
    case const int &m => &m;
  };
}
// CHECK-LABEL: define {{.*}}@_Z8extendedv(
// CHECK: store i32 3, ptr %[[A:ref.tmp[0-9]*]],
// CHECK: store ptr %[[A]], ptr %m,
// CHECK: }
int extended() {
  constexpr const int &a = 3;
  constexpr const int &b = 4;
  return match constexpr (ce() ? a : b) -> int {
    case const int &m => m;
  };
}

// A class value that points to a local object, and a constexpr variable.
struct Pointer { const int *p; int k; };
// CHECK-LABEL: define {{.*}}@_Z18class_with_pointerv(
// CHECK: store ptr %z, ptr %p,
// CHECK: store %struct.Pointer { ptr null, i32 1 }, ptr %[[TEMP:ref.tmp[0-9]*]],
// CHECK-NEXT: %[[FIELD:.*]] = getelementptr inbounds i8, ptr %[[TEMP]], i64 0
// CHECK-NEXT: store ptr %z, ptr %[[FIELD]],
// CHECK-NOT: call {{.*}}@_Z2cev
// CHECK: }
int class_with_pointer() {
  constexpr int z = 9, w = 8;
  constexpr const int *p = ce() ? &z : &w;
  return *p + match constexpr (Pointer{ce() ? &z : &w, 1}, ce()) -> int {
    case [Pointer m, true] => *m.p;
    case _ => 0;
  } + [&] {
    return match constexpr (Pointer{ce() ? &z : &w, 1}) -> int {
      case Pointer m => *m.p;
    };
  }();
}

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

// A temporary that a consteval function makes, and that the subject changes.
consteval int immediate(int x) { return x; }
constexpr int &&increment(int &&x) {
  x += ce() ? 1 : 2;
  return static_cast<int &&>(x);
}
// CHECK-LABEL: define {{.*}}@_Z19immediate_temporaryv(
// CHECK-NOT: call {{.*}}increment
// CHECK: store i32 43,
// CHECK: }
int immediate_temporary() {
  return match constexpr (increment(immediate(42))) -> int {
    case int &&m => m;
  };
}

// The elements of a temporary: the patterns read one object.
constexpr const Q &same(const Q &q) { return q; }
constexpr Q make_elements() { return {5, ce() ? 3 : 4}; }
constexpr int elements(int n) {
  return match constexpr (same(make_elements())) -> int {
    case [4, _] => 4;
    case [5, 3] => n ? elements(n - 1) + 1 : 20;
    case _ => 0;
  };
}
static_assert(elements(2) == 22);
