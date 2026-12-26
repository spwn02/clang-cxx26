// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify -fblocks %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify -fopenmp %s
// expected-no-diagnostics

// P2688R6 [stmt.pre]: a case condition that selects between alternatives is
// expanded once for each candidate, with its handler, which is transformed for
// each of them. A statement in the handler that has a case condition of its
// own is part of that transformation, so the parser leaves it as written for
// the expansion of the handler to expand. The code of the handler that is in
// a block or in the region of a construct of OpenMP is part of the handler
// too (the region is a captured statement); the parser took the statement of
// the condition in them for one that is not in a handler and expanded it
// where it is written, and the transformation of the handler asserted
// ('transforming an if statement whose case condition was expanded').

struct P { int a, b; };

#if __has_extension(blocks)
int in_block(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto k = ^{
      if (case [1, int w] or [int w, 1] = q)
        return w + v;
      return -5;
    };
    return k();
  }
  return -1;
}

int in_block_with_match(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int (^k)() = ^{
      match (q) {
        case [1, int w] or [int w, 1] => { return w + v; }
        case _ => { return -5; }
      }
    };
    return k();
  }
  return -1;
}

// A block that is not in a handler.
int block_alone(P q) {
  auto k = ^{
    if (case [1, int w] or [int w, 1] = q)
      return w;
    return -5;
  };
  return k();
}
#endif

#ifdef _OPENMP
int in_region(P p, P q) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p) {
#pragma omp parallel
    {
      if (case [1, int w] or [int w, 1] = q) {
#pragma omp critical
        r = w + v;
      }
    }
    return r;
  }
  return -1;
}

// A region that is not in a handler.
int region_alone(P q) {
  int r = 0;
#pragma omp parallel
  {
    if (case [1, int w] or [int w, 1] = q) {
#pragma omp critical
      r = w;
    }
  }
  return r;
}
#endif
