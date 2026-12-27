// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The arm with a pack in its pattern (`[0, auto&&... rest]`) covers what the
// pack expands to once the subject is known, and the arms around it are
// redundant or not as for any other pattern. The pack is declared with a pack
// type, which depends on an instantiation until it is expanded; an arm that
// depends on one was taken for an arm that may be useful (it may not apply at
// all, until the substitution that settles it), and a redundant arm after it,
// or the pack arm after a wildcard, was never told.

struct Agg3 { int a, b, c; };
struct Agg1 { int a; };

int wildcard_first(Agg3 w) {
  return match (w) {
    case _ => 1;
    case [0, auto&&... rest] => 2; // expected-error {{match case is redundant}}
  };
}

int wildcard_after_pack(Agg3 w) {
  return match (w) {
    case [auto&&... rest] => 1;
    case _ => 2; // expected-error {{match case is redundant}}
  };
}

int narrower_after_pack(Agg3 w) {
  return match (w) {
    case [0, auto&&... rest] => 1;
    case [0, 1, 2] => 2; // expected-error {{match case is redundant}}
    case _ => 3;
  };
}

int repeated_pack_arm(Agg3 w) {
  return match (w) {
    case [0, auto&&... rest] => 1;
    case [0, auto&&... rest] => 2; // expected-error {{match case is redundant}}
    case _ => 3;
  };
}

int repeated_catch_all_pack_arm(Agg3 w) {
  return match (w) {
    case [auto&&... rest] => 1;
    case [auto&&... rest] => 2; // expected-error {{match case is redundant}}
  };
}

// The arms that are useful stay so.
int pack_then_wildcard(Agg3 w) {
  return match (w) {
    case [0, auto&&... rest] => 1;
    case _ => 2;
  };
}

int different_first_element(Agg3 w) {
  return match (w) {
    case [0, auto&&... rest] => 1;
    case [1, auto&&... rest] => 2;
    case _ => 3;
  };
}

int pack_after_narrower(Agg3 w) {
  return match (w) {
    case [0, 1, 2] => 1;
    case [0, auto&&... rest] => 2;
    case _ => 3;
  };
}

int pack_of_none(Agg1 w) {
  return match (w) {
    case [0, auto&&... rest] => 1;
    case [int x, auto&&... rest] => 2;
  };
}

int pack_alone_is_exhaustive(Agg3 w) {
  return match (w) {
    case [auto&&... rest] => sizeof...(rest);
  };
}

// The subject of a template is not known before the substitution: the arms
// are not redundant before then (a type that is not decomposable does not
// have the pack arm, and takes the wildcard).
template <class T> int dependent_subject(T w) {
  return match (w) {
    case [auto&&... rest] => 1;
    case _ => 2;
  };
}
int use = dependent_subject(Agg3{}) + dependent_subject(0);

auto generic = [](auto w) {
  return match (w) {
    case [auto&&... rest] => 1;
    case _ => 2;
  };
};
int use_generic = generic(Agg3{}) + generic(0);
