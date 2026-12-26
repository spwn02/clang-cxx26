// RUN: %clang_cc1 -std=c++2d -ast-print %s | FileCheck %s

// A statement whose case condition was expanded keeps an empty compound
// statement where the handler was written, and the handler is in the
// instantiations of the condition (see ast-print-expanded-case-condition.cpp).
// A statement in the handler of another one is part of the handler that the
// outer statement prints, and prints its own handler the same way.

struct Pair { int first; int second; };
int sink(int);

int if_in_if(Pair p, Pair q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q)
      return sink(v + w);
  }
  return 0;
}
// CHECK-LABEL: int if_in_if(Pair p, Pair q) {
// CHECK:      if (case [0, int v] || [int v, 0] = p) {
// CHECK-NEXT:   if (case [1, int w] || [int w, 1] = q)
// CHECK-NEXT:     return sink(v + w);
// CHECK-NEXT: }
// CHECK-NEXT: return 0;

int unbraced(Pair p, Pair q) {
  if (case [0, int v] or [int v, 0] = p)
    if (case [1, int w] or [int w, 1] = q)
      return sink(v + w);
  return 0;
}
// CHECK-LABEL: int unbraced(Pair p, Pair q) {
// CHECK:      if (case [0, int v] || [int v, 0] = p)
// CHECK-NEXT:   if (case [1, int w] || [int w, 1] = q)
// CHECK-NEXT:     return sink(v + w);
// CHECK-NEXT: return 0;

int while_in_while(Pair p, Pair q) {
  int r = 0;
  while (case [0, int v] or [int v, 0] = p) {
    while (case [1, int w] or [int w, 1] = q) {
      r += v + w;
      break;
    }
    break;
  }
  return r;
}
// CHECK-LABEL: int while_in_while(Pair p, Pair q) {
// CHECK:      while (case [0, int v] || [int v, 0] = p)
// CHECK-NEXT:   {
// CHECK-NEXT:     while (case [1, int w] || [int w, 1] = q)
// CHECK-NEXT:       {
// CHECK-NEXT:         r += v + w;
// CHECK-NEXT:         break;
// CHECK-NEXT:       }
// CHECK-NEXT:     break;
// CHECK-NEXT:   }

int for_in_if(Pair p, Pair q) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p) {
    for (int i = 0; case [1, int w] or [int w, 1] = q; i += v) {
      r += w + i;
      break;
    }
  }
  return r;
}
// CHECK-LABEL: int for_in_if(Pair p, Pair q) {
// CHECK:      if (case [0, int v] || [int v, 0] = p) {
// CHECK-NEXT:   for (int i = 0; case [1, int w] || [int w, 1] = q; i += v) {
// CHECK-NEXT:     r += w + i;
// CHECK-NEXT:     break;
// CHECK-NEXT:   }
// CHECK-NEXT: }

int three_levels(Pair p, Pair q, Pair r) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      if (case [2, int x] or [int x, 2] = r)
        return sink(v + w + x);
    }
  }
  return 0;
}
// CHECK-LABEL: int three_levels(Pair p, Pair q, Pair r) {
// CHECK:      if (case [0, int v] || [int v, 0] = p) {
// CHECK-NEXT:   if (case [1, int w] || [int w, 1] = q) {
// CHECK-NEXT:     if (case [2, int x] || [int x, 2] = r)
// CHECK-NEXT:       return sink(v + w + x);
// CHECK-NEXT:   }
// CHECK-NEXT: }

int rest_of_the_condition(Pair p, Pair q, bool b) {
  if (case [0, int v] or [int v, 0] = p and b) {
    if (case [1, int w] or [int w, 1] = q and v > 0)
      return sink(v + w);
  }
  return 0;
}
// CHECK-LABEL: int rest_of_the_condition(Pair p, Pair q, bool b) {
// CHECK:      if (case [0, int v] || [int v, 0] = p && b) {
// CHECK-NEXT:   if (case [1, int w] || [int w, 1] = q && v > 0)
// CHECK-NEXT:     return sink(v + w);
// CHECK-NEXT: }

int in_match_arm(Pair p, Pair q) {
  match (p) {
    case [0, int v] or [int v, 0] => {
      if (case [1, int w] or [int w, 1] = q)
        return sink(v + w);
      return 0;
    }
    case _ => return 1;
  }
}
// CHECK-LABEL: int in_match_arm(Pair p, Pair q) {
// CHECK:      case [0, int v] || [int v, 0] => {
// CHECK-NEXT:   if (case [1, int w] || [int w, 1] = q)
// CHECK-NEXT:     return sink(v + w);
// CHECK-NEXT:   return 0;
// CHECK-NEXT: }

int in_lambda(Pair p, Pair q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto f = [&] {
      if (case [1, int w] or [int w, 1] = q)
        return sink(v + w);
      return 0;
    };
    return f();
  }
  return 0;
}
// CHECK-LABEL: int in_lambda(Pair p, Pair q) {
// CHECK:      if (case [0, int v] || [int v, 0] = p) {
// CHECK:        if (case [1, int w] || [int w, 1] = q)
// CHECK-NEXT:     return sink(v + w);
