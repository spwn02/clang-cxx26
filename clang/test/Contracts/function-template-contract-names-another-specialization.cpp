// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -DDO_EXPRESSION %s
// RUN: %clang_cc1 -std=c++29 -emit-llvm -o - -DDO_EXPRESSION %s | FileCheck %s
// expected-no-diagnostics

// The contract specifiers of a specialization are instantiated when it is
// used, and the function whose body is instantiated can name another
// specialization of its own template (or the same specialization again): the
// contract specifier of that one is instantiated while the scope of the one
// that names it is still the outer scope, and the parameters of both are
// instantiated locals of the same template. A scope that is merged with the
// parent scope is one for the members of a local class, which are the
// instantiations of a scope that exists; for anything else it is an assertion
// ('Instantiated local in inner and outer scopes').

template <int N> int f(int n) pre(n > 0) {
  if constexpr (N == 0)
    return n;
  else
    return f<N - 1>(n);
}

template <class A, class... B> int sum(A a, B... b) pre(a >= 0) post(r : r >= 0) {
  if constexpr (sizeof...(B) == 0)
    return a;
  else
    return a + sum(b...);
}

template <class T> T result_name(T q) post(r : r > 0) {
  if constexpr (sizeof(T) == sizeof(int))
    return result_name<long long>(q);
  else
    return q;
}

template <class T> auto deduced(T q) post(r : r > 0) {
  if constexpr (sizeof(T) == sizeof(int))
    return deduced<long long>(q);
  else
    return q;
}

template <class T> T lambda(T q) pre([&] { return q > 0; }()) {
  if constexpr (sizeof(T) == sizeof(int))
    return lambda<long long>(q);
  else
    return q;
}

#ifdef DO_EXPRESSION
template <class T> T block_and_do(T q) pre(do { T z = q; do_return z > 0; }) {
  if constexpr (sizeof(T) == sizeof(int))
    return block_and_do<long long>(q);
  else
    return q;
}
#endif

struct S {
  template <int N> int m(int n) pre(n > 0) {
    if constexpr (N == 0)
      return n;
    else
      return m<N - 1>(n) + S().m<0>(n);
  }
};

// The function that is a member of a local class is the one that has the scope
// of the function that has the class, and it is a specialization too.
template <class T> int local_class(T q) {
  struct L {
    int m(int n) pre(n > 0) { return n; }
  };
  return L().m(q);
}

int use() {
  return f<2>(5) + sum(1, 2, 3) + result_name(1) + deduced(1) + lambda(1) +
#ifdef DO_EXPRESSION
         block_and_do(1) +
#endif
         S().m<2>(1) + local_class(1);
}

// CHECK-DAG: define {{.*}} @_Z1fILi2EEii
// CHECK-DAG: define {{.*}} @_Z1fILi1EEii
// CHECK-DAG: define {{.*}} @_Z1fILi0EEii
// CHECK-DAG: define {{.*}} @_Z3sumIiJiiEEiT_DpT0_
// CHECK-DAG: define {{.*}} @_Z3sumIiJiEEiT_DpT0_
// CHECK-DAG: define {{.*}} @_Z3sumIiJEEiT_DpT0_
// CHECK-DAG: define {{.*}} @_Z11result_nameIiET_S0_
// CHECK-DAG: define {{.*}} @_Z11result_nameIxET_S0_
