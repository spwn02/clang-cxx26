// RUN: %clang_cc1 -verify -fopenmp -fopenmp-version=52 -fsyntax-only %s

int x;
#pragma omp groupprivate(x) // expected-error {{unexpected OpenMP directive '#pragma omp groupprivate'}}
