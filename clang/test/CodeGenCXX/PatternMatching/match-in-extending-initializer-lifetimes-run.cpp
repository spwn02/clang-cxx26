// RUN: %clangxx -std=c++29 -O0 %s -o %t && %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t && %t

// The initializer of the object that holds the subject of a match, and of the
// range of a loop, extends the lifetime of the temporaries in it and of the
// subjects of the matches in it. Each is destroyed once, in the reverse order
// of construction.

extern "C" int strcmp(const char *, const char *);
extern "C" int printf(const char *, ...);

static char Log[256];
static int Len;
static void put(char C) { Log[Len++] = C; }

struct S {
  int V;
  S(int V) : V(V) {}
  S(const S &O) : V(O.V) {}
  ~S() {
    put('~');
    put('0' + V);
  }
};
struct R {
  int A[2] = {1, 2};
  R(const S &) {}
  ~R() {
    put('~');
    put('R');
  }
  int *begin() { return A; }
  int *end() { return A + 2; }
};
const S &use(const S &O, const S & = 9) { return O; }

static int Failed;
static void expect(int Line, const char *Expected) {
  Log[Len] = 0;
  if (strcmp(Log, Expected) != 0) {
    printf("line %d: %s, expected %s\n", Line, Log, Expected);
    Failed = 1;
  }
  Len = 0;
}
#define EXPECT(X) expect(__LINE__, X)

template <class T> void inTemplate(T N) {
  if (case const S &Q = match (S(N)) -> S { case const S &X => S(3); })
    put('i');
  EXPECT("i~3~2");
  match (match (S(N)) -> S { case const S &X => S(3); }) {
    case const S &Q => put('i');
  };
  EXPECT("i~3~2");
}

int main() {
  if (case const S &Q = match (S(2)) -> S { case const S &X => S(3); })
    put('i');
  EXPECT("i~3~2");

  while (case const S &Q = match (S(2)) -> S { case const S &X => S(3); }) {
    put('i');
    break;
  }
  EXPECT("i~3~2");

  for (int I : R(match (S(2)) -> const S & { case const S &X => X; }))
    put('0' + I);
  EXPECT("12~R~2");

  match (match (S(2)) -> S { case const S &X => S(3); }) {
    case const S &Q => put('i');
  };
  EXPECT("i~3~2");

  match (use(match (S(2)) -> S { case const S &X => S(3); }, S(4))) {
    case const S &Q => put('0' + Q.V);
  };
  EXPECT("3~4~3~2");

  // The temporary is only made for one of the operands.
  for (int B = 0; B != 2; ++B) {
    match (B ? match (S(2)) -> S { case const S &X => S(3); } : S(5)) {
      case const S &Q => put('0' + Q.V);
    };
    if (B)
      EXPECT("3~3~2");
    else
      EXPECT("5~5");
  }

  inTemplate(2);
  return Failed;
}
