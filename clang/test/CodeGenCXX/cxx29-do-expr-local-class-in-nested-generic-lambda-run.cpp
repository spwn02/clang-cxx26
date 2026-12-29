// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A do-expression in a generic lambda that is in another generic lambda has the
// template parameters of both around it: a local class in it is another one for
// each argument of the inner lambda.

extern "C" int printf(const char *, ...);

auto placeholders = [](auto p) {
  return [](auto q) {
    return do {
      struct A {
        decltype(q) m;
      };
      do_return (int)sizeof(A);
    };
  }(p);
};

auto listOutside = []<class T>(T p) {
  return [](auto q) {
    return do {
      struct A {
        T n;
        decltype(q) m[2];
      };
      do_return (int)sizeof(A);
    };
  }(p);
};

auto listInside = [](auto p) {
  return []<class T>(T q) {
    return do {
      enum { Size = sizeof(T) };
      struct A {
        T m[2];
        int size() { return sizeof(m) + Size; }
      };
      do_return A{}.size();
    };
  }(p);
};

template <class T> int inTemplate(T t) {
  return [](auto p) {
    return [](auto q) {
      return do {
        struct A {
          T a;
          decltype(p) b;
          decltype(q) c;
        };
        do_return (int)sizeof(A);
      };
    }(p);
  }(t);
}

// The arm of a match and the handler of an if statement.
auto inMatch = [](auto p) {
  return [](auto q) {
    return match (q) {
      case auto v => do {
        struct A {
          decltype(v) m;
        };
        do_return (int)sizeof(A);
      };
    };
  }(p);
};

auto inHandler = [](auto p) {
  return [](auto q) {
    if (case 1 or 2 = q) {
      struct A {
        decltype(q) m[3];
      };
      return (int)sizeof(A);
    }
    return 0;
  }(p);
};

// Three of them, and the value of a member.
auto threeLambdas = [](auto p) {
  return [](auto q) {
    return [&](auto r) {
      auto v = r;
      return do {
        struct A {
          decltype(v) m[3];
        };
        A a{v, v, v};
        do_return (int)sizeof(A) * 100 + a.m[2];
      };
    }(q);
  }(p);
};

int failures = 0;

void check(const char *name, int got, int expected) {
  if (got == expected)
    return;
  ++failures;
  printf("%s: %d, not %d\n", name, got, expected);
}

int main() {
  constexpr int Long = sizeof(long long), Int = sizeof(int);
  check("placeholders", placeholders(1), Int);
  check("placeholders", placeholders(1ll), Long);
  check("placeholders", placeholders('a'), 1);
  check("listOutside", listOutside(1), 3 * Int);
  check("listOutside", listOutside('a'), 3);
  check("listInside", listInside(1), 3 * Int);
  check("listInside", listInside('a'), 3);
  check("inTemplate", inTemplate(1), 3 * Int);
  check("inTemplate", inTemplate('a'), 3);
  check("inMatch", inMatch(1), Int);
  check("inMatch", inMatch('a'), 1);
  check("inHandler", inHandler(1), 3 * Int);
  check("inHandler", inHandler(1ll), 3 * Long);
  check("threeLambdas", threeLambdas(7), 300 * Int + 7);
  check("threeLambdas", threeLambdas((char)5), 305);
  return failures != 0;
}
