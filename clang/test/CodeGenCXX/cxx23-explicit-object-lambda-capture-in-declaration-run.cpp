// RUN: %clangxx -std=c++23 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++23 -O2 %s -o %t
// RUN: %t

// A call of a lambda with an explicit object parameter that captures a variable
// by copy and names it in its trailing return type: the type of the call is the
// type of the variable, and the result is read from the copy in the closure
// (see SemaCXX/cxx23-explicit-object-lambda-capture-in-declaration.cpp).

template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

int copy() {
  int cap = 10;
  auto l = [cap](this auto &&self) -> decltype(cap) { return cap + 1; };
  cap = 100; // does not change the copy
  auto x = l();
  static_assert(same<decltype(x), int>);
  return x == 11 && l() == 11 ? 0 : 1;
}

int copy_default() {
  int cap = 20;
  auto l = [=](this auto &&self) -> decltype(cap) { return cap + 2; };
  cap = 200;
  auto x = l();
  return x == 22 && l() == 22 ? 0 : 1;
}

int by_reference() {
  int cap = 30;
  auto l = [&cap](this auto &&self) -> decltype(cap) { return cap + 3; };
  cap = 300; // the reference sees it
  auto x = l();
  return x == 303 && l() == 303 ? 0 : 1;
}

template <class T> int in_template(T t) {
  auto l = [t](this auto &&self) -> decltype(t) { return t + 4; };
  auto x = l();
  static_assert(same<decltype(x), T>);
  return x == t + 4 && l() == t + 4 ? 0 : 1;
}

int nested() {
  int cap = 5;
  auto outer = [cap](this auto &&self) {
    auto inner = [cap](this auto &&s) -> decltype(cap) { return cap * 2; };
    auto x = inner();
    return x + cap; // 10 + 5
  };
  return outer() == 15 ? 0 : 1;
}

int main() {
  if (int r = copy())
    return 1 + r;
  if (int r = copy_default())
    return 2 + r;
  if (int r = by_reference())
    return 3 + r;
  if (int r = in_template(10) + in_template(10L))
    return 4 + r;
  if (int r = nested())
    return 5 + r;
  return 0;
}
