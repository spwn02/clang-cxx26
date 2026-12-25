// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A match expression creates its pattern variables, and the variable that
// holds its subject, when it is evaluated, and they end with the
// full-expression the match is part of: the initializer of a constexpr
// variable. The result of a match that is the address of one of them, or a
// reference to one, must not be a constant expression ([expr.const]: the
// address of an object whose lifetime ended is not a permitted result; a
// pattern variable is a variable of the selected case, [expr.match]).
//
// At block scope the variable was found to be constexpr-referenceable from the
// initialized variable (both belong to the function), so the result was kept
// and the next evaluation that read it asserted ("missing value for local
// variable"); at namespace scope the pattern variable reports global storage,
// so the result asserted in CheckLValueConstantExpression ("have call index
// for global lvalue"). Each form is in its own function so that a regression
// names the form that broke.

struct P { int a; int b; };

void block_scope_pointer() {
  constexpr const int *p = match (5) -> const int * { case int x => &x; }; // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                                                                           // expected-note {{pointer to 'x' is not a constant expression}} \
                                                                           // expected-note 0+ {{}} \
                                                                           // expected-warning 0+ {{}}
}

void block_scope_pointer_read() {
  constexpr const int *p = match (5) -> const int * { case int x => &x; }; // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                                                                           // expected-note {{pointer to 'x' is not a constant expression}} \
                                                                           // expected-note 0+ {{}} \
                                                                           // expected-warning 0+ {{}}
  static_assert(*p == 5); // expected-error {{static assertion expression is not an integral constant expression}} \
                          // expected-note 0+ {{}}
}

void block_scope_reference() {
  constexpr const int &r = match (5) -> const int & { case int x => x; }; // expected-error {{constexpr variable 'r' must be initialized by a constant expression}} \
                                                                          // expected-note {{reference to 'x' is not a constant expression}} \
                                                                          // expected-note 0+ {{}} \
                                                                          // expected-warning 0+ {{}}
  static_assert(r == 5); // expected-error {{static assertion expression is not an integral constant expression}} \
                         // expected-note 0+ {{}}
}

void block_scope_decomposition() {
  constexpr const int *p = match (P{1, 2}) -> const int * { case [int a, int b] => &b; }; // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                                                                                          // expected-note 1+ {{is not a constant expression}} \
                                                                                          // expected-note 0+ {{}} \
                                                                                          // expected-warning 0+ {{}}
  static_assert(*p == 2); // expected-error {{static assertion expression is not an integral constant expression}} \
                          // expected-note 0+ {{}}
}

constexpr const int *namespace_scope_pointer = match (5) -> const int * { case int ns_x1 => &ns_x1; }; // expected-error {{constexpr variable 'namespace_scope_pointer' must be initialized by a constant expression}} \
                                                                                               // expected-note {{pointer to 'ns_x1' is not a constant expression}} \
                                                                                               // expected-note 0+ {{}} \
                                                                                               // expected-warning 0+ {{}}

constexpr const int &namespace_scope_reference = match (5) -> const int & { case int ns_x2 => ns_x2; }; // expected-error {{constexpr variable 'namespace_scope_reference' must be initialized by a constant expression}} \
                                                                                                 // expected-note {{reference to 'ns_x2' is not a constant expression}} \
                                                                                                 // expected-note 0+ {{}} \
                                                                                                 // expected-warning 0+ {{}}

constexpr const int *namespace_scope_decomposition = match (P{1, 2}) -> const int * { case [int ns_a, int ns_b] => &ns_b; }; // expected-error {{constexpr variable 'namespace_scope_decomposition' must be initialized by a constant expression}} \
                                                                                                                     // expected-note 1+ {{is not a constant expression}} \
                                                                                                                     // expected-note 0+ {{}} \
                                                                                                                     // expected-warning 0+ {{}}

// What stays accepted: the value of a pattern variable, the address of an object
// the subject refers to (it outlives the match), and a pattern variable that is
// only used inside the initializer.
constexpr int global = 5;

void accepted_forms() {
  constexpr int by_value = match (5) -> int { case int x => x; };
  static_assert(by_value == 5);
  constexpr const int *outer = match (global) -> const int * { case const int &x => &x; };
  static_assert(*outer == 5);
  constexpr int through_address = match (5) -> int { case int x => *(&x); };
  static_assert(through_address == 5);
}

constexpr int by_value_at_namespace_scope = match (5) -> int { case int ns_x3 => ns_x3; };
static_assert(by_value_at_namespace_scope == 5);
constexpr const int *outer_at_namespace_scope = match (global) -> const int * { case const int &ns_x4 => &ns_x4; };
static_assert(*outer_at_namespace_scope == 5);

// The variable that holds the subject ends with the match too: a reference
// pattern variable, or a decomposition of a subject that is a temporary, binds
// into it. At block scope the holding variable was found to belong to the
// function that encloses the initialized variable, and at namespace scope it
// read as a constexpr object of static storage, so a pointer to it was a
// constant expression that dangled.
struct Q { int a; int b; };

void block_scope_subject_reference() {
  constexpr const int *p = match (5) -> const int * { case const int &r => &r; }; // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                                                                                  // expected-note 1+ {{is not a constant expression}} \
                                                                                  // expected-note 0+ {{}} \
                                                                                  // expected-warning 0+ {{}}
}

void block_scope_subject_class_reference() {
  constexpr const Q *p = match (Q{1, 2}) -> const Q * { case const Q &q => &q; }; // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                                                                                  // expected-note 1+ {{is not a constant expression}} \
                                                                                  // expected-note 0+ {{}} \
                                                                                  // expected-warning 0+ {{}}
  static_assert(p->a == 1); // expected-error {{static assertion expression is not an integral constant expression}} \
                            // expected-note 0+ {{}}
}

void block_scope_subject_decomposition_reference() {
  constexpr const int *p = match (Q{1, 2}) -> const int * { case [const int &qa, const int &qb] => &qb; }; // expected-error {{constexpr variable 'p' must be initialized by a constant expression}} \
                                                                                                           // expected-note 1+ {{is not a constant expression}} \
                                                                                                           // expected-note 0+ {{}} \
                                                                                                           // expected-warning 0+ {{}}
  static_assert(*p == 2); // expected-error {{static assertion expression is not an integral constant expression}} \
                          // expected-note 0+ {{}}
}

constexpr const int *namespace_scope_subject_reference = match (5) -> const int * { case const int &ns_r1 => &ns_r1; }; // expected-error {{constexpr variable 'namespace_scope_subject_reference' must be initialized by a constant expression}} \
                                                                                                                        // expected-note 1+ {{is not a constant expression}} \
                                                                                                                        // expected-note 0+ {{}} \
                                                                                                                        // expected-warning 0+ {{}}

constexpr const Q *namespace_scope_subject_class_reference = match (Q{1, 2}) -> const Q * { case const Q &ns_q => &ns_q; }; // expected-error {{constexpr variable 'namespace_scope_subject_class_reference' must be initialized by a constant expression}} \
                                                                                                                           // expected-note 1+ {{is not a constant expression}} \
                                                                                                                           // expected-note 0+ {{}} \
                                                                                                                           // expected-warning 0+ {{}}

constexpr const int *namespace_scope_subject_decomposition_reference = match (Q{1, 2}) -> const int * { case [const int &ns_qa, const int &ns_qb] => &ns_qb; }; // expected-error {{constexpr variable 'namespace_scope_subject_decomposition_reference' must be initialized by a constant expression}} \
                                                                                                                                                              // expected-note 1+ {{is not a constant expression}} \
                                                                                                                                                              // expected-note 0+ {{}} \
                                                                                                                                                              // expected-warning 0+ {{}}

// A subject that is a global is not a temporary of the match: the reference
// designates the global, which outlives the match.
constexpr Q global_q = {3, 4};

void global_subject_reference() {
  constexpr const Q *p = match (global_q) -> const Q * { case const Q &q => &q; };
  static_assert(p == &global_q);
  constexpr const int *b = match (global_q) -> const int * { case [const int &qa, const int &qb] => &qb; };
  static_assert(b == &global_q.b);
}

constexpr const Q *namespace_scope_global_subject = match (global_q) -> const Q * { case const Q &ns_gq => &ns_gq; };
static_assert(namespace_scope_global_subject == &global_q);
