// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A jump in an arm of a match in a template: the function that was instantiated
// keeps the arms as the template has them next to those that run, and the check
// of the jumps of the function looked at the first ones only, whose labels are
// the labels of the template (an assertion), and not at the arms that run.

int trace;
struct D {
  int v;
  D(int v) : v(v) { trace = trace * 10 + v; }
  ~D() { trace = trace * 10 + v; }
};

template <class T> int forward(T k) {
  match (k) {
    case 1 => goto done;
    case 2 => { D d(7); goto done; }
    case _ => ;
  }
  return 1;
done:
  return 2;
}

template <class T> int backward(T k) {
  int n = 0;
again:
  ++n;
  match (k) {
    case 0 => ;
    case int q if (q > 0) => { --k; goto again; }
    case _ => return -1;
  }
  return n;
}

template <class T> int in_expression(T k) {
  int r = 5;
  r = match (k) -> int { case 1 => 1; case 2 => goto done; case _ => do -> int { goto other; }; };
  return r;
done:
  return r + 10;
other:
  return r + 20;
}

// Out of the block of the variable that the match initializes: the variable is
// not constructed, and not destroyed.
template <class T> int out_of_an_initializer(T k) {
  {
    D d = match (k) -> int { case 1 => 1; case _ => goto done; };
    return d.v;
  }
done:
  return 2;
}

// Several copies of one arm, with a label of its own.
template <class T> int with_or_pattern(T k) {
  int n = 0;
  match (k) {
    case (1 or 2 or 3) => {
    more:
      if (++n < k) goto more;
      if (n == 3) goto three;
    }
    case _ => n = 9;
  }
  return n;
three:
  return 33;
}

template <class T> int in_lambda(T k) {
  return [&] {
    match (k) { case 1 => goto done; case _ => ; }
    return 1;
  done:
    return 2;
  }();
}

template <class T> int nested(T k, T l) {
  match (k) {
    case 1 => match (l) { case 1 => goto inner; case 2 => goto outer; case _ => ; }
    case _ => ;
  }
  return 0;
inner:
  return 1;
outer:
  return 2;
}

template <class T> int address_of_a_label(T k) {
  void *p = &&zero;
  match (k) {
    case 1 => p = &&one;
    case _ => ;
  }
  goto *p;
zero:
  return 0;
one:
  return 1;
}

template <class T> int constexpr_match(T k) {
  match constexpr (sizeof(T)) {
    case sizeof(char) => goto small;
    case _ => ;
  }
  return 1;
small:
  return 2;
}

int main() {
  if (forward(1) != 2 || trace != 0) return 1;
  if (forward(2) != 2 || trace != 77) return 2;
  if (forward(3) != 1) return 3;
  if (backward(3) != 4 || backward(-1) != -1) return 4;
  if (in_expression(1) != 1 || in_expression(2) != 15 || in_expression(3) != 25) return 5;
  trace = 0;
  if (out_of_an_initializer(1) != 1 || trace != 11) return 6;
  if (out_of_an_initializer(4) != 2 || trace != 11) return 7;
  if (with_or_pattern(1) != 1 || with_or_pattern(2) != 2 || with_or_pattern(3) != 33 || with_or_pattern(4) != 9) return 8;
  if (in_lambda(1) != 2 || in_lambda(2) != 1) return 9;
  if (nested(1, 1) != 1 || nested(1, 2) != 2 || nested(1, 3) != 0 || nested(2, 1) != 0) return 10;
  if (address_of_a_label(1) != 1 || address_of_a_label(2) != 0) return 11;
  if (constexpr_match('a') != 2 || constexpr_match(1) != 1) return 12;
  auto generic = [](auto k) {
    match (k) { case 1 => goto done; case _ => ; }
    return 1;
  done:
    return 2;
  };
  if (generic(1) != 2 || generic(2L) != 1) return 13;
}
