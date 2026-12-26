// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A match whose subject names a pack: the match expression carries the pack to
// the expansion that is outside of it (`match (qs) { ... } && ...`, one match
// for each element), in a function body and in the predicate of a function
// contract specifier, as a lambda carries what its body names. The variable of
// a pattern ("case int w") is initialized from the subject: it was diagnosed
// as "initializer contains unexpanded parameter pack" where the pattern is
// parsed, in a plain function body too. A match that is not expanded is still
// diagnosed. What is run is in Runnable/match-with-pack-subject.cpp.

template <class... Qs>
bool all_positive(Qs... qs) {
  return (match (qs) { case 0 => false; case auto w => w > 0; } && ...);
}
template <class... Qs>
int count_positive(Qs... qs) {
  return (match (qs) { case 0 => 0; case int w => w > 0 ? 1 : 0; } + ...);
}
template <class... Qs>
int with_contract(Qs... qs) pre((match (qs) { case 0 => false; case auto w => w > 0; } && ...)) { return sizeof...(Qs); }
template <class... Qs>
int in_contract_assert(Qs... qs) {
  contract_assert((match (qs) { case 0 => false; case auto w => w > 0; } && ...));
  return 0;
}
template <class... Qs>
bool in_lambda(Qs... qs) {
  return [&] { return (match (qs) { case 0 => false; case auto w => w > 0; } && ...); }();
}
template <class... Qs>
bool with_statement_match(Qs... qs) {
  return ([&] { match (qs) { case 0 => return false; case auto w => return w > 0; } }() && ...);
}
int use() {
  return all_positive(1, 2, 3) + count_positive(1, 2, 3) + with_contract(1, 2) +
         in_contract_assert(1) + in_lambda(1, 2) + with_statement_match(1, 2);
}

// Not expanded.
template <class... Qs>
int not_expanded(Qs... qs) {
  return match (qs) { case 0 => 0; case int w => w; }; // expected-error {{expression contains unexpanded parameter pack 'qs'}}
}
template <class... Qs>
int not_expanded_in_contract(Qs... qs) pre(match (qs) { case 0 => false; case int w => w > 0; }) { return 0; } // expected-error {{expression contains unexpanded parameter pack 'qs'}}
