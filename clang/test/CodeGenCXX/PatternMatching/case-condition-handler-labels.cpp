// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 \
// RUN:   -Wall -Wunreachable-code -verify %s -o /dev/null

// expected-no-diagnostics

// A label in the handler of a case condition that is expanded for each of its
// candidates belongs to the copy of the handler of that candidate: the program
// jumps inside the copy, and out of it to a label of the function.

struct P { int a, b; };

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

// A label in front of an if.
int label_before_if(P p) {
  if (case [0, int v] or [int v, 0] = p) {
  top:
    if (v > 3)
      return 1000 + v;
    ++v;
    goto top;
  }
  return -1;
}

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

template <class T>
int template_inside(T p) {
  if (case [0, int v] or [int v, 0] = p) {
    goto done;
  done:
    return v;
  }
  return -1;
}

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

// Each result is checked by the sum of the differences against the value
// computed by hand; the function returns 0 when all of them are right.

// O0-LABEL: define {{.*}} @use_inside(
// O2-LABEL: define {{.*}} @use_inside(
// O2: ret i32 0
extern "C" int use_inside() {
  int bad = 0;
  bad += forward_inside({0, 5}) != 5;
  bad += forward_inside({5, 0}) != 5;
  bad += forward_inside({1, 1}) != -1;
  bad += backward_inside({0, 5}) != 20;
  bad += backward_inside({7, 0}) != 21;
  bad += label_before_if({0, 1}) != 1004;
  bad += label_before_if({9, 0}) != 1009;
  bad += two_labels({0, 1}) != 11;
  bad += two_labels({9, 0}) != 12;
  bad += two_labels({1, 1}) != 0;
  return bad;
}

// O0-LABEL: define {{.*}} @use_statements(
// O2-LABEL: define {{.*}} @use_statements(
// O2: ret i32 0
extern "C" int use_statements() {
  int bad = 0;
  bad += in_while({0, 5}) != 5;
  bad += in_while({5, 0}) != 5;
  bad += in_while({1, 1}) != 0;
  bad += in_for({0, 5}) != 15;
  bad += in_for({5, 0}) != 15;
  bad += in_match_arm({0, 5}) != 5;
  bad += in_match_arm({5, 0}) != 5;
  bad += in_match_arm({1, 1}) != -1;
  bad += lambda_labels({0, 5}) != 305;
  bad += lambda_labels({5, 0}) != 305;
  return bad;
}

// O0-LABEL: define {{.*}} @use_out(
// O2-LABEL: define {{.*}} @use_out(
// O2: ret i32 0
extern "C" int use_out() {
  int bad = 0;
  bad += out_forward({0, 1}) != 1;
  bad += out_forward({0, 9}) != 100;
  bad += out_forward({9, 0}) != 100;
  bad += out_forward({1, 1}) != -1;
  bad += out_backward({0, 5}) != 305;
  bad += out_backward({5, 0}) != 305;
  return bad;
}

// O0-LABEL: define {{.*}} @use_nested(
// O2-LABEL: define {{.*}} @use_nested(
// O2: ret i32 0
extern "C" int use_nested() {
  int bad = 0;
  bad += inner_to_outer({0, 5}, {1, 2}) != 1007;
  bad += inner_to_outer({5, 0}, {2, 1}) != 1007;
  bad += inner_to_outer({0, 5}, {1, 9}) != 5;
  bad += inner_to_outer({5, 0}, {9, 1}) != 5;
  bad += inner_labels({0, 5}, {1, 2}) != 502;
  bad += inner_labels({5, 0}, {2, 1}) != 502;
  return bad;
}

// O0-LABEL: define {{.*}} @use_templates(
// O2-LABEL: define {{.*}} @use_templates(
// O2: ret i32 0
extern "C" int use_templates() {
  int bad = 0;
  bad += template_inside(P{0, 5}) != 5;
  bad += template_inside(P{5, 0}) != 5;
  bad += template_inside(P{1, 1}) != -1;
  bad += template_out(P{0, 1}) != 1;
  bad += template_out(P{9, 0}) != 100;
  bad += template_out(P{0, 9}) != 100;
  bad += template_out(P{1, 1}) != -1;
  bad += template_inner_to_outer(P{0, 5}, {1, 2}) != 1007;
  bad += template_inner_to_outer(P{5, 0}, {2, 9}) != 1005;
  return bad;
}
