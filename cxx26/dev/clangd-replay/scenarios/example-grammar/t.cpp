#include <grammar.h>
grammar!(calc {
  expr   = term (("+" / "-") term)*;
  term   = factor (("*" / "/") factor)*;
  factor = number / "(" expr ")";
  number = ['0'-'9']+;
});
calc::term sum;
auto parsed = calc::parse_expr("1+2");
grammar!(typo { expr = trem; term = "x"; });
grammar!(partial { a = te; b = a "y"; c = "z"; });
auto typo_parsed = typo::parse_term("x");
