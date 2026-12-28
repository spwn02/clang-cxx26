// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++20 -fsyntax-only -verify %s

// A function type in a lambda-expression is substituted twice when it has an
// attribute (as the modified and as the equivalent type): its parameters were
// taken for those of the lambda-expression, and an assertion failed.

template <class T> int in_body(T t) {
  return [](T u) {
    int (__attribute__((ms_abi)) *p)(T a, decltype(a) b) = nullptr;
    using F = T (__attribute__((ms_abi)) *)(T, T);
    return sizeof(int (__attribute__((ms_abi)) *)(T)) + (p == nullptr) + sizeof(F) + u;
  }(t);
}
template <class T>
auto in_signature(T t) -> decltype([] { return sizeof(int (__attribute__((ms_abi)) *)(T)); }());
template <class T> struct InClass {
  static constexpr int N = [] { return sizeof(int (__attribute__((ms_abi)) *)(T)); }();
};

// The parameters of the lambda-expression are still those that its body names.
template <class T> constexpr int own_parameters(T t) {
  return [](T a, decltype(a) b, int (*f)(T c, decltype(c) d)) {
    return f(a, b);
  }(t, 2, [](T x, T y) { return x * 10 + y; });
}
static_assert(own_parameters(4) == 42);
static_assert(InClass<int>::N == sizeof(void *));

template <class T> int error(T t) {
  return [] { // expected-note {{while substituting into a lambda expression here}}
    int (__attribute__((ms_abi)) *p)(T a) = 1; // expected-error {{cannot initialize a variable of type}}
    return 0;
  }();
}

int use() {
  in_signature(1);
  return in_body(1) + error(1); // expected-note {{in instantiation of function template specialization 'error<int>' requested here}}
}
