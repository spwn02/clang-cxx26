// RUN: %clang_analyze_cc1 -std=c++29 -analyzer-checker=core,deadcode,cplusplus,unix.Malloc,alpha.deadcode.UnreachableCode,debug.ExprInspection -analyzer-config aggressive-binary-operation-simplification=true -verify %s

// The control flow graph of a function has the code of the instantiations of an
// expansion statement ('template for'), one for each element of the range, one
// after the other. The analyzer follows it: the declarations that the statement
// makes (the init-statement, the range or its decomposition) are executed
// before the first element, and each element is analyzed with its own value.

void clang_analyzer_eval(bool);
void *malloc(unsigned long);
void free(void *);

struct Arr {
  int d[3];
  constexpr const int *begin() const { return d; }
  constexpr const int *end() const { return d + 3; }
};
struct Pair {
  int a;
  int b;
};

// Each element is analyzed with its own value.
void each_element() {
  template for (auto v : {1, 2}) {
    clang_analyzer_eval(v == 1); // expected-warning {{TRUE}} expected-warning {{FALSE}}
  }
}

// The iterable range is declared by the statement: its elements are read from
// an initialized object.
int iterable_range(const Arr &a) {
  int s = 0;
  template for (int v : a) {
    s += v;
  }
  return s;
}

int destructurable_range(Pair p) {
  int s = 0;
  template for (auto v : p) {
    s += v;
  }
  return s;
}

// What an element overwrites in the next one is no dead store.
int overwritten_by_the_next(int a, int b) {
  int t;
  template for (auto v : {a, b}) {
    t = v;
  }
  return t;
}

// A store that nothing reads is still one.
int dead_store() {
  int x = 1;
  x = 2; // expected-warning {{Value stored to 'x' is never read}}
  x = 3;
  return x;
}

// The code that an element does not run, because of its value, is no dead code:
// it is run by an other element.
int branch_per_element(int k) {
  template for (auto v : {1, 2}) {
    if (v == 1)
      k += 1;
    else
      k += 2;
  }
  return k;
}

// A bug in the code of one element is one.
void null_in_one_element() {
  template for (auto v : {1, 2}) {
    int *p = nullptr;
    if (v == 2)
      *p = 1; // expected-warning {{Dereference of null pointer (loaded from variable 'p')}}
  }
}

// What an element allocates and the next one overwrites is lost.
void leak_between_elements() {
  int *p = nullptr;
  template for (auto v : {1, 2}) {
    p = (int *)malloc(4);
    (void)v; // expected-warning {{Potential leak of memory pointed to by 'p'}}
  }
  free(p);
}

// The init-statement runs once, before the first element: what it allocates is
// released by the last one, and not twice.
void init_statement() {
  template for (int *p = (int *)malloc(4); auto v : {1, 2}) {
    if (v == 2)
      free(p);
  }
}

// The decomposition of a range that is a temporary, and the elements.
Pair make();
int temporary_range() {
  int s = 0;
  template for (auto v : make()) {
    s += v;
  }
  return s;
}
