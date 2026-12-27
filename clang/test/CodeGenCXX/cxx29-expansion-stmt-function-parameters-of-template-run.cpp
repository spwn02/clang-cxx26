// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t | FileCheck %s

// The body of a `template for` whose range does not depend on the template (a
// braced list of values) is copied where the template is written, not where it
// is instantiated, and the copies name the parameters of the function that is
// being defined: a parameter pack ('Ts... ts'), and a parameter whose type is
// made of the template parameters in another way than 'T' and 'T &' ('V<T>',
// 'T *', 'T (&)[N]', 'V<T>' of a template template parameter). The parameters
// of a function are not substituted until it is instantiated: they stay what
// they are, and the instantiation of the function makes the copies of the
// body for its arguments. The compiler asserted that no instantiation was
// found for the parameter ("declaration not instantiated in this scope"), which
// valid code reached.

template <class T> struct V { T n; };
struct Tri { int a, b, c; };
extern "C" int printf(const char *, ...);

// A function parameter pack: its size, a fold over it, in a nested expansion
// statement, and in a lambda that captures it.
template <class... Ts> int pack_size(Ts... ts) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w + (int)sizeof...(ts); }
  return s;
}
template <class... Ts> int pack_fold(Ts... ts) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w * (ts + ... + 0); }
  return s;
}
template <class... Ts> int pack_expansion(Ts... ts) {
  int s = 0;
  template for (auto w : {1, 2}) {
    int a[] = {w, (int)ts...};
    s += a[0] + (int)(sizeof(a) / sizeof(int));
  }
  return s;
}
template <class... Ts> int pack_in_lambda(Ts... ts) {
  int s = 0;
  template for (auto w : {1, 2}) {
    auto l = [=](auto k) { return k + (ts + ... + 0); };
    s += l(w);
  }
  return s;
}
template <class... Ts> int pack_nested(Ts... ts) {
  int s = 0;
  template for (auto w : {1, 2}) {
    template for (auto x : {10, 20})
      { s += w * x + (int)sizeof...(Ts) + (int)sizeof...(ts); }
  }
  return s;
}
// The type of the pack is made of the template parameters in other ways.
template <class... Ts> int pack_of_class(V<Ts>... v) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w + (v.n + ... + 0); }
  return s;
}
template <class... Ts> int pack_of_references(const Ts &...v) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w + (v + ... + 0); }
  return s;
}
template <class... Ts> int pack_of_forwarding(Ts &&...ts) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w + (static_cast<int>(ts) + ... + 0); }
  return s;
}
template <class... Ts> int pack_of_pointers(Ts *...ts) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w + (*ts + ... + 0); }
  return s;
}
template <class T, class... Ts> int pack_after_array(T (&a)[3], Ts... ts) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w * a[1] + (ts + ... + 0); }
  return s;
}
// A parameter that is not a pack, of a type that is made of the template
// parameters.
template <class T> int of_class(V<T> v) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w + v.n; }
  return s;
}
template <class T> int of_pointer(T *v) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w + *v; }
  return s;
}
template <class T, unsigned N> int of_array(const T (&a)[N]) {
  int s = 0;
  template for (auto w : {1, 2}) {
    for (unsigned i = 0; i < N; ++i)
      s += w * a[i];
  }
  return s;
}
template <template <class> class W, class T> int of_template_template(W<T> v) {
  int s = 0;
  template for (auto w : {1, 2}) { s += w + v.n; }
  return s;
}
template <class T> int of_decltype(T t) {
  int s = 0;
  template for (auto w : {1, 2}) {
    decltype(t) copy = t;
    s += w + copy;
  }
  return s;
}
// A member function template of a class template: the parameter pack of the
// member, and the member of the class.
template <class T> struct Holder {
  T base;
  template <class... Us> int run(Us... us) {
    int s = 0;
    template for (auto w : {1, 2}) {
      s += w * (int)base + (int)sizeof...(us) + (us + ... + 0);
    }
    return s;
  }
};
// A pattern in the body, with a pattern pack, over a subject that is a
// parameter, and a pack in the lambda of the body.
template <class... Ts> int pattern_with_pack(Tri p, Ts... ts) {
  int s = 0;
  template for (auto w : {1, 2}) {
    auto l = [&](auto k) {
      if (case [0, auto &&...r] = p)
        return k + (r + ... + 0) + (ts + ... + 0);
      return (int)sizeof...(ts);
    };
    s += l(w);
  }
  return s;
}
template <class... Ts> int pattern_with_pack_by_copy(Tri p, Ts... ts) {
  int s = 0;
  template for (auto w : {1, 2}) {
    auto l = [=](auto k) {
      if (case [int h, auto &&...r] = p)
        return k + (r + ... + 0) + (ts + ... + 0);
      return 0;
    };
    s += l(w);
  }
  return s;
}

int main() {
  int x = 5, y = 4, z = 5;
  int arr3[3] = {7, 8, 9};
  int arr[3] = {1, 2, 3};
  // (1 + 3) + (2 + 3)
  printf("pack_size %d\n", pack_size(1, 2, 3));
  // 1 * 6 + 2 * 6
  printf("pack_fold %d\n", pack_fold(1, 2, 3));
  // (1 + 4) + (2 + 4)
  printf("pack_expansion %d\n", pack_expansion(1, 2, 3));
  // (1 + 6) + (2 + 6)
  printf("pack_in_lambda %d\n", pack_in_lambda(1, 2, 3));
  // sum of w * x over the four pairs is 90, and 2 + 2 is added for each
  printf("pack_nested %d\n", pack_nested(1, 2));
  // (1 + 3) + (2 + 3)
  printf("pack_of_class %d\n", pack_of_class(V<int>{1}, V<long>{2}));
  // (1 + 3) + (2 + 3)
  printf("pack_of_references %d\n", pack_of_references(1, 2));
  // (1 + 6) + (2 + 6)
  printf("pack_of_forwarding %d\n", pack_of_forwarding(1, 2, 3));
  // (1 + 9) + (2 + 9)
  printf("pack_of_pointers %d\n", pack_of_pointers(&y, &z));
  // (1 * 8 + 30) + (2 * 8 + 30)
  printf("pack_after_array %d\n", pack_after_array(arr3, 10, 20));
  // (1 + 3) + (2 + 3)
  printf("of_class %d\n", of_class(V<int>{3}));
  // (1 + 5) + (2 + 5)
  printf("of_pointer %d\n", of_pointer(&x));
  // (1 + 2 + 3) * (1 + 2)
  printf("of_array %d\n", of_array(arr));
  // (1 + 7) + (2 + 7)
  printf("of_template_template %d\n", of_template_template(V<int>{7}));
  // (1 + 5) + (2 + 5)
  printf("of_decltype %d\n", of_decltype(5));
  // (1 * 10 + 2 + 3) + (2 * 10 + 2 + 3)
  printf("member %d\n", Holder<int>{10}.run(1, 2));
  // The pattern matches (a is 0): r is 2, 3 and ts is 10, 20: (1 + 5 + 30) +
  // (2 + 5 + 30)
  printf("pattern_with_pack %d\n", pattern_with_pack(Tri{0, 2, 3}, 10, 20));
  // r is 2, 3 and ts is 100: (1 + 5 + 100) + (2 + 5 + 100)
  printf("pattern_with_pack_by_copy %d\n",
         pattern_with_pack_by_copy(Tri{1, 2, 3}, 100));
  return 0;
}

// CHECK: pack_size 9
// CHECK-NEXT: pack_fold 18
// CHECK-NEXT: pack_expansion 11
// CHECK-NEXT: pack_in_lambda 15
// CHECK-NEXT: pack_nested 106
// CHECK-NEXT: pack_of_class 9
// CHECK-NEXT: pack_of_references 9
// CHECK-NEXT: pack_of_forwarding 15
// CHECK-NEXT: pack_of_pointers 21
// CHECK-NEXT: pack_after_array 84
// CHECK-NEXT: of_class 9
// CHECK-NEXT: of_pointer 13
// CHECK-NEXT: of_array 18
// CHECK-NEXT: of_template_template 17
// CHECK-NEXT: of_decltype 13
// CHECK-NEXT: member 40
// CHECK-NEXT: pattern_with_pack 73
// CHECK-NEXT: pattern_with_pack_by_copy 213
