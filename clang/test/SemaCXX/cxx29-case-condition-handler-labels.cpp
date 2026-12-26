// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify -Wall -Wunreachable-code -Wunused-label %s

// P2688R6 [stmt.pre]: a case condition whose pattern selects between
// alternatives (an or-pattern with bindings, a braced alternative, a pack of an
// inferred arity) is expanded into one condition for each candidate, and the
// handler is a copy for each of them. A label in the handler belongs to the
// copy: a jump inside a handler stays in it. The copies used to share the label
// that was written, which designated the statement of the last copy, and the
// jump of every other copy was a jump into the statement of that one ("jump
// enters a statement controlled by a pattern condition"; an assertion for a
// match, one for the control-flow graph of a label in front of an if).

struct P { int a, b; };

// ---- a jump and its label inside a handler -------------------------------------

int forward_inside(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    goto done;
  done:
    return v;
  }
  return -1;
}

int backward_inside(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int n = 0;
  again:
    n += v;
    if (n < 20)
      goto again;
    return n;
  }
  return -1;
}

// A label in front of an if (the control-flow graph of the handler).
int label_before_if(P p) {
  if (case [0, int v] or [int v, 0] = p) {
  top:
    if (v > 3)
      return 1;
    ++v;
    goto top;
  }
  return -1;
}

// A label that nothing jumps to, in front of an if: a node of the control-flow
// graph of each copy.
int unused_label_before_if(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    [[maybe_unused]] lab:
    if (v > 3)
      return 1;
    return v;
  }
  return -1;
}

// Two labels, one used by a jump from the other copy's side of the statement.
int two_labels(P p) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p) {
    if (v > 3)
      goto big;
    r = 1;
    goto out;
  big:
    r = 2;
  out:
    r += 10;
  }
  return r;
}

// ---- the other statements and the arms of a match ------------------------------

int in_while(P p) {
  int r = 0;
  while (case [0, int v] or [int v, 0] = p) {
    goto done;
  done:
    r = v;
    break;
  }
  return r;
}

int in_for(P p) {
  int r = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    if (i == 3)
      goto done;
    r += v;
    continue;
  done:
    break;
  }
  return r;
}

int in_match_arm(P p) {
  match (p) {
    case [0, int v] or [int v, 0] => {
      goto done;
    done:
      return v;
    }
    case _ => return -1;
  }
}

// ---- a jump out of a handler, to a label that is not in it ---------------------

int out_forward(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (v > 3)
      goto out;
    return v;
  }
  return -1;
out:
  return 100;
}

int out_backward(P p) {
  int n = 0;
retry:
  ++n;
  if (case [0, int v] or [int v, 0] = p) {
    if (n < 3)
      goto retry;
    return n * 100 + v;
  }
  return -1;
}

// ---- statements in the handler ---------------------------------------------------

// A jump from a handler to a label in the handler of the statement around it.
int inner_to_outer(P p, P q) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      if (w > 3)
        goto outer_label;
      r += w;
    }
    r += 1000;
  outer_label:
    r += v;
  }
  return r;
}

// Labels of the statements in the handlers of both.
int inner_labels(P p, P q) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      goto inner;
    inner:
      r = w;
    }
    goto outer;
  outer:
    r += v * 100;
  }
  return r;
}

// A lambda in the handler has its own labels, for each copy of the handler.
int lambda_labels(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](int k) {
      goto skip;
    skip:
      return k + 1;
    };
    return g(2) * 100 + v;
  }
  return -1;
}

// ---- the same in templates -------------------------------------------------------

template <class T>
int template_inside(T p) {
  if (case [0, int v] or [int v, 0] = p) {
    goto done;
  done:
    return v;
  }
  return -1;
}
template int template_inside<P>(P);

template <class T>
int template_out(T p) {
  if (case [0, int v] or [int v, 0] = p) {
    if (v > 3)
      goto out;
    return v;
  }
  return -1;
out:
  return 100;
}
template int template_out<P>(P);

template <class T>
int template_inner_to_outer(T p, P q) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      if (w > 3)
        goto outer_label;
      r += w;
    }
    r += 1000;
  outer_label:
    r += v;
  }
  return r;
}
template int template_inner_to_outer<P>(P, P);

// ---- a jump into a handler is still a jump into a statement --------------------

int into(P p) {
  goto inside; // expected-error {{cannot jump from this goto statement to its label}}
  if (case [0, int v] or [int v, 0] = p) { // expected-note {{jump enters a statement controlled by a pattern condition}}
  inside:
    return v;
  }
  return -1;
}

int into_from_handler(P p, P q) {
  if (case [int a, int b] = p) {
    goto inner; // expected-error {{cannot jump from this goto statement to its label}}
    if (case [1, int w] or [int w, 1] = q) { // expected-note {{jump enters a statement controlled by a pattern condition}}
    inner:
      return w + a + b;
    }
  }
  return -1;
}

int out_of_the_handler(P p) {
  if (case [0, int v] or [int v, 0] = p) { // expected-note {{jump enters a statement controlled by a pattern condition}}
  here:
    return v;
  }
  goto here; // expected-error {{cannot jump from this goto statement to its label}}
}

// The label of a handler is not the label of a function that has one of the
// name in a block of its own.
int labels_of_both(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    goto same;
  same:
    return v;
  }
  {
    goto same_again;
  same_again:
    return 0;
  }
}
