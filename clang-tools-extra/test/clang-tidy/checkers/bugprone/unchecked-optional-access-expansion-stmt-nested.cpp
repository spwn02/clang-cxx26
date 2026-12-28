// RUN: %check_clang_tidy -std=c++26-or-later %s bugprone-unchecked-optional-access %t -- -- -I %S/Inputs/unchecked-optional-access

// A function whose only access is in an instantiation of an expansion statement
// in an instantiation of another one, or in a lambda there.

#include "absl/types/optional.h"

struct P { int a; const absl::optional<int> &b; };
void sink(int);
void sink(const absl::optional<int> &);

void nested(P p, P r) {
  template for (auto &x : {p, r}) {
    template for (auto &&e : x) {
      if constexpr (requires { e.value(); })
        sink(e.value());
        // CHECK-MESSAGES: :[[@LINE-1]]:14: warning: unchecked access to optional value
    }
  }
}

void nested_checked(P p, P r) {
  template for (auto &x : {p, r}) {
    template for (auto &&e : x) {
      if constexpr (requires { e.value(); })
        if (e.has_value())
          sink(e.value());
    }
  }
}

// In a template the number of the elements is not known, and nothing is
// instantiated yet.
template <class T> int dependent(T range) {
  int sum = 0;
  template for (auto &x : range) {
    template for (auto &&e : x) {
      if constexpr (requires { e.value(); })
        sum += e.value();
        // CHECK-MESSAGES: :[[@LINE-1]]:16: warning: unchecked access to optional value
    }
  }
  return sum;
}
struct PP { P p; };
int use_dependent(PP p) { return dependent(p); }

// The elements that the pack of a structured binding holds.
struct O { absl::optional<int> a, b; };
struct OO { O p, q; };
template <class T> int binding_pack(T range) {
  int sum = 0;
  template for (auto [...m] : range) {
    sum += (0 + ... + (m ? *m : 0));
    sum += (0 + ... + *m);
    // CHECK-MESSAGES: :[[@LINE-1]]:24: warning: unchecked access to optional value
  }
  return sum;
}
template <class T> int binding_pack_outside(T object) {
  auto [first, ...rest] = object;
  return (0 + ... + *rest);
  // CHECK-MESSAGES: :[[@LINE-1]]:22: warning: unchecked access to optional value
}
int use_binding_packs(OO o) { return binding_pack(o) + binding_pack_outside(o.p); }
