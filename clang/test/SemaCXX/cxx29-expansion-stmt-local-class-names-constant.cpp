// RUN: %clang_cc1 -std=c++29 -fsyntax-only -Wno-return-stack-address -verify %s

// A local class in an expansion statement can name a constant of the enclosing
// function, as one that is not in an expansion statement can: that is no
// odr-use if the value is read.

constexpr int function() {
  const int m = 3;
  int r = 0;
  template for (constexpr int i : {1, 2}) {
    struct L {
      int q = m;
      constexpr int f() { return m * i; }
    };
    r += L().q + L().f();
  }
  return r;
}
static_assert(function() == 15);

constexpr int handler() {
  return match (3) {
    case const int m => do -> int {
      template for (constexpr int i : {1}) {
        struct L { constexpr int f() { return m; } };
        do_return L().f();
      }
      do_return 0;
    };
  };
}
static_assert(handler() == 3);

constexpr int orPattern() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int {
      const int z = do -> int {
        template for (constexpr int i : {1}) {
          struct L { int q = m; };
          do_return L().q;
        }
        do_return 0;
      };
      do_return z;
    };
    case _ => 0;
  };
}
static_assert(orPattern() == 3);

int odrUse(int a) { // expected-note {{declared here}}
  const int m = 3; // expected-note {{declared here}}
  template for (constexpr int i : {1}) { // expected-note 0+ {{in instantiation}}
    struct L { // expected-note 0+ {{in instantiation}}
      const int *p() { return &m; } // expected-error {{reference to local variable 'm' declared in enclosing function 'odrUse'}}
      int f() { return a; } // expected-error {{reference to local variable 'a' declared in enclosing function 'odrUse'}}
    };
    return *L().p() + L().f(); // expected-note 0+ {{in instantiation}}
  }
  return 0;
}
