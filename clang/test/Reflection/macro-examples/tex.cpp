// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -ferror-limit=0 -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -ferror-limit=0 -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not=fix-it:
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -ferror-limit=0 -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_BRACE -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=phi %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=area %s 2>&1 | FileCheck %s --check-prefix=VARAST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_COMMAND -Rmacro-role -Xclang -code-completion-at=%s:78:43 %s -o - 2>&1 | FileCheck %s --check-prefix=COMMAND --implicit-check-not='documentation= [' --implicit-check-not=label=sin --implicit-check-not=COMPLETION: --implicit-check-not=error:
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_BARE -Rmacro-role -Xclang -code-completion-at=%s:82:38 %s -o - 2>&1 | FileCheck %s --check-prefix=BARE --implicit-check-not=label=sin --implicit-check-not=label=upsilon --implicit-check-not=COMPLETION: --implicit-check-not=error:
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_NESTED -Rmacro-role -Xclang -code-completion-at=%s:86:49 %s -o - 2>&1 | FileCheck %s --check-prefix=NESTED --implicit-check-not=label=sin --implicit-check-not='documentation= [' --implicit-check-not=COMPLETION: --implicit-check-not=error:
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_VARIABLE -Rmacro-role -Xclang -code-completion-at=%s:90:50 %s -o - 2>&1 | FileCheck %s --check-prefix=VARIABLE --implicit-check-not=label=frac --implicit-check-not='macro completion' --implicit-check-not=error:
// RUN: %python %S/Inputs/gen_large.py tex 200 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// tex! (cxx26/examples/macros/include/tex.h): diagnostics and their fix-its,
// token roles, the shape of the expansion (a folded constant and a formula
// with variables), completion of the commands, and a large input.

#include <tex.h>

#if defined(CASE_DIAG)

auto typo = tex!(\farc{1}{2}); // expected-error {{unknown command '\farc'; did you mean '\frac'?}}
auto unknown = tex!(\foo{1}); // expected-error {{unknown command '\foo'}}
auto one_argument = tex!(\frac{1}); // expected-error {{\frac expects 2 arguments}}
auto no_argument = tex!(\frac); // expected-error {{\frac expects 2 arguments}}
auto root_argument = tex!(\sqrt 4); // expected-error {{\sqrt expects 1 argument}}
auto dangling = tex!(1 +); // expected-error {{expected an operand after '+'}}
auto dangling_cdot = tex!(2 \cdot); // expected-error {{expected an operand after '\cdot'}}
auto operator_after_operator = tex!(1 + \times 2); // expected-error {{expected an operand after '+'}}
auto exponent = tex!(x^y); // expected-error {{exponent must be an integer}} expected-error {{use of undeclared identifier 'x'}} expected-error {{use of undeclared identifier 'y'}}
auto exponent_fraction = tex!(2^{1.5}); // expected-error {{exponent must be an integer}}
auto exponent_sign = tex!(2^-1); // expected-error {{exponent must be an integer}}
auto exponent_missing = tex!(2^); // expected-error {{exponent must be an integer}}
auto exponent_huge = tex!(2^100); // expected-error {{exponent is out of range}}
auto zero = tex!(\frac{1}{0}); // expected-error {{division by zero}}
auto zero_slash = tex!(2 / 0); // expected-error {{division by zero}}
auto zero_of_sum = tex!(1 / (2 - 2)); // expected-error {{division by zero}}
auto zero_power = tex!(0^{-1}); // expected-error {{division by zero}}
auto negative_root = tex!(\sqrt{-4}); // expected-error {{square root of a negative number}}
auto too_big = tex!((10^{60})^{6}); // expected-error {{value is out of range}}
auto too_big_sum = tex!(10^{60} 10^{60} 10^{60} 10^{60} 10^{60} 10^{60}); // expected-error {{value is out of range}}
auto too_big_number = tex!(100000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000); // expected-error {{value is out of range}}
auto stray_right = tex!((1 \right)); // expected-error {{unexpected '\right'}}
auto left_alone = tex!(\left(1 + 2)); // expected-error {{expected '\right' before ')'}}
auto left_without_paren = tex!(\left 1); // expected-error {{expected '(' after \left}}
auto star = tex!(1 * 2); // expected-error {{unexpected '*'}}
auto subscript_missing = tex!(x_); // expected-error {{expected a subscript after '_'}}
auto subscript_real = tex!(x_{1.5}); // expected-error {{a subscript must be an integer expression}}
auto subscript_command = tex!(x_{\pi}); // expected-error {{a subscript must be an integer expression}}
auto empty_group = tex!(\sqrt{}); // expected-error {{expected a formula in '{}'}}
auto caret_first = tex!(^2); // expected-error {{unexpected '^'}}
auto dollar = tex!(1 + a$); // expected-error {{unexpected 'a$'}}
auto backslash_last = tex!(1 + \); // expected-error {{expected a command name after '\'}}
auto upsilon = tex!(\upsilon); // expected-warning {{\u used with no following hex digits; treating as '\' followed by identifier}} expected-error {{unknown command '\upsilon'; did you mean '\epsilon'?}}
auto empty = tex!(); // expected-error {{expression macro 'tex' reported an error}} expected-note@*:* {{constexpr message with tag 'tex': tex! expects a formula}} expected-note@*:* 2 {{in call to}}

#elif defined(CASE_BRACE)

// The compiler rejects an unbalanced brace before the macro runs.
auto unbalanced = tex!(\sqrt{2); // expected-error {{expected '}'}}

#elif defined(CASE_VALID)

constexpr double phi = tex!(\frac{1 + \sqrt{5}}{2});
double area(double d) { return tex!(\frac{\pi}{4} d^2); }
double product(double alpha, double beta) { return tex!(\alpha \cdot \beta); }
double bracketed(double d) { return tex!(\left(d + 1\right) \times 2); }

#elif defined(CASE_FAIL)

// The macro reports an error.
double failed = tex!(\frac{1 + \sqrt{5}}{0});

#elif defined(CASE_COMPLETE_COMMAND)

double command(double d) { return tex!(\fr ); }

#elif defined(CASE_COMPLETE_BARE)

double bare(double d) { return tex!(\ ); }

#elif defined(CASE_COMPLETE_NESTED)

double nested(double d) { return tex!(\frac{1}{\ } + 2); }

#elif defined(CASE_COMPLETE_VARIABLE)

double variable(double alpha) { return tex!(2 + a ); }

#elif defined(CASE_RECOVER)

// The recovery is do { (void)(v1); ... (void)(vn); do_return 0.0; }: it
// parses, so the invocation reports no "in expansion of" note.
double recovered = tex!(q + \fr{1}{2}); // expected-error {{unknown command '\fr'}} expected-error {{use of undeclared identifier 'q'}}
// Each variable once, in source order, Greek commands included; the recovery is a double.
double variables = tex!(u \alpha \foo v); // expected-error {{unknown command '\foo'}} expected-error {{use of undeclared identifier 'u'}} expected-error {{use of undeclared identifier 'alpha'}} expected-error {{use of undeclared identifier 'v'}}
// A formula with no variable recovers do { do_return 0.0; }: nothing else is reported.
double none = tex!(\frac{1}{0}); // expected-error {{division by zero}}
static_assert(tex!(\frac{1}{0}) == 1.0); // expected-error {{division by zero}}
// The recovery is a double, so a use of it is checked against that type.
auto recovered_member = tex!(\frac{1}{0}).no_such_member; // expected-error {{division by zero}} expected-error {{member reference base type 'double' is not a structure or union}}
// An undeclared variable drops only its own statement: the declared ones
// beside it are still parsed (the RECAST lines below).
double k = 2, beta = 3;
double good_and_bad = tex!(k + z \beta \foo); // expected-error {{unknown command '\foo'}} expected-error {{use of undeclared identifier 'z'}}
// In a function template the recovery parses at the definition, and the
// instantiation reports nothing more (no consteval-only value).
template <class T> double in_template() { return tex!(k + w \foo); } // expected-error {{unknown command '\foo'}} expected-error {{use of undeclared identifier 'w'}}
double instantiated = in_template<int>();

#endif

// Each error is at the user's token, or covers the tokens at fault: a command
// is its backslash and name, an argument is its braces, a sum is all of it.
// WHERE: tex.cpp:24:18:{24:18-24:23}: error: unknown command '\farc'; did you mean '\frac'?
// WHERE: tex.cpp:25:21:{25:21-25:25}: error: unknown command '\foo'
// WHERE: tex.cpp:26:26:{26:26-26:31}: error: \frac expects 2 arguments
// WHERE: tex.cpp:28:27:{28:27-28:32}: error: \sqrt expects 1 argument
// WHERE: tex.cpp:29:24: error: expected an operand after '+'
// WHERE: tex.cpp:30:29:{30:29-30:34}: error: expected an operand after '\cdot'
// WHERE: tex.cpp:32:24: error: exponent must be an integer
// WHERE: tex.cpp:36:29: error: exponent is out of range
// WHERE: tex.cpp:37:26:{37:26-37:29}: error: division by zero
// WHERE: tex.cpp:38:28: error: division by zero
// WHERE: tex.cpp:39:29:{39:29-39:36}: error: division by zero
// WHERE: tex.cpp:41:32:{41:32-41:36}: error: square root of a negative number
// WHERE: tex.cpp:42:21:{42:21-42:34}: error: value is out of range
// WHERE: tex.cpp:43:25:{43:25-43:72}: error: value is out of range
// WHERE: tex.cpp:45:28:{45:28-45:34}: error: unexpected '\right'
// WHERE: tex.cpp:46:35: error: expected '\right' before ')'
// WHERE: tex.cpp:50:31: error: a subscript must be an integer expression
// WHERE: tex.cpp:52:30:{52:30-52:32}: error: expected a formula in '{}'
// \upsilon: the lexer's -Wunicode warning at '\u' (it still lexes '\' and the
// name), then the macro's error over the two tokens (G2: no way around it).
// WHERE: tex.cpp:56:21: warning: \u used with no following hex digits; treating as '\' followed by identifier [-Wunicode]
// WHERE: tex.cpp:56:21:{56:21-56:29}: error: unknown command '\upsilon'; did you mean '\epsilon'?

// The fix-its: the near command, a missing argument group after the first
// one, and (what it is worth) the near letter for '\upsilon'. No other error
// has one.
// FIXIT: tex.cpp:24:18: error: unknown command '\farc'; did you mean '\frac'?
// FIXIT: fix-it:"{{.*}}tex.cpp":{24:18-24:23}:"\\frac"
// FIXIT: tex.cpp:26:26: error: \frac expects 2 arguments
// FIXIT: fix-it:"{{.*}}tex.cpp":{26:34-26:34}:"{}"
// FIXIT: tex.cpp:56:21: error: unknown command '\upsilon'; did you mean '\epsilon'?
// FIXIT: fix-it:"{{.*}}tex.cpp":{56:21-56:29}:"\\epsilon"

// Each command is a macro (18) on the backslash and on the name: two tokens;
// each number is a number (25).
// Nothing else has a role: not the operators, not the variables (a Greek
// letter is the C++ variable it names, and it is highlighted as one).
// ROLE: tex.cpp:66:35: remark: macro role kind=25 modifiers=0
// ROLE: tex.cpp:66:45: remark: macro role kind=25 modifiers=0
// ROLE: tex.cpp:66:49: remark: macro role kind=25 modifiers=0
// ROLE: tex.cpp:66:29: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:66:30: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:66:39: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:66:40: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:67:48: remark: macro role kind=25 modifiers=0
// ROLE: tex.cpp:67:53: remark: macro role kind=25 modifiers=0
// ROLE: tex.cpp:67:37: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:67:38: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:67:43: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:67:44: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:68:64: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:68:65: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:69:52: remark: macro role kind=25 modifiers=0
// ROLE: tex.cpp:69:68: remark: macro role kind=25 modifiers=0
// ROLE: tex.cpp:69:42: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:69:43: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:69:53: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:69:54: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:69:61: remark: macro role kind=18 modifiers=0
// ROLE: tex.cpp:69:62: remark: macro role kind=18 modifiers=0

// The expansion of a formula with no variable: the value, as one literal
// under the invocation, and no call or operator left.
// AST: Dumping phi:
// AST: VarDecl {{.*}} phi 'const double' constexpr cinit
// AST: value: Float 1.618034e+00
// AST: CXXMacroInvocationExpr {{.*}} 'double'
// AST: FloatingLiteral {{.*}} 'double' 1.618034e+00
// AST-NOT: CallExpr
// AST-NOT: BinaryOperator

// The expansion of a formula with a variable: the constant part (pi / 4) is
// one literal, a power is a product, and each variable is a cast of the
// user's own token (at 67:51, so the editor shows the parameter).
// VARAST: Dumping area:
// VARAST: CXXMacroInvocationExpr {{.*}} 'double'
// VARAST: ParenExpr
// VARAST: BinaryOperator {{.*}} 'double' '*'
// VARAST: FloatingLiteral {{.*}} 'double' 7.853982e-01
// VARAST: ParenExpr
// VARAST: BinaryOperator {{.*}} 'double' '*'
// VARAST: CXXStaticCastExpr {{.*}} 'double' static_cast<double> <NoOp>
// VARAST: ImplicitCastExpr {{.*}}tex.cpp:67:51> 'double' <LValueToRValue>
// VARAST: DeclRefExpr {{.*}}<col:51> 'double' lvalue ParmVar {{.*}} 'd' 'double'
// VARAST: CXXStaticCastExpr {{.*}} 'double' static_cast<double> <NoOp>
// VARAST: ImplicitCastExpr {{.*}}tex.cpp:67:51> 'double' <LValueToRValue>
// VARAST: DeclRefExpr {{.*}}<col:51> 'double' lvalue ParmVar {{.*}} 'd' 'double'
// VARAST-NOT: FloatingLiteral

// The macro reports an error: the roles it set for the commands before it
// are still reported, after the error, so a wrong formula keeps its colours.
// FAILROLE: tex.cpp:{{[0-9]+}}:41: error: division by zero
// FAILROLE: tex.cpp:74:28: remark: macro role kind=25 modifiers=0 expansion=
// FAILROLE: tex.cpp:74:38: remark: macro role kind=25 modifiers=0 expansion=
// FAILROLE: tex.cpp:74:42: remark: macro role kind=25 modifiers=0 expansion=
// FAILROLE: tex.cpp:74:22: remark: macro role kind=18 modifiers=0 expansion=
// FAILROLE: tex.cpp:74:23: remark: macro role kind=18 modifiers=0 expansion=
// FAILROLE: tex.cpp:74:32: remark: macro role kind=18 modifiers=0 expansion=
// FAILROLE: tex.cpp:74:33: remark: macro role kind=18 modifiers=0 expansion=

// Completing '\fr': every command, as a keyword (6) with its form as detail
// and a sentence as documentation, then every Greek letter. \frac and \sqrt
// insert their brace groups, as a snippet with a tab stop in each; the other
// commands are plain text. No other candidate: no ordinary C++ completion (a
// "COMPLETION:" line), no sin, and no documentation left empty.
// COMMAND: remark: macro completion kind=6 label=frac insert=frac{$1}{$2} detail=\frac{a}{b} documentation=A fraction: the numerator a over the denominator b, each in braces. snippet=1
// COMMAND: remark: macro completion kind=6 label=sqrt insert=sqrt{$1} detail=\sqrt{x} documentation=The square root of x, in braces. snippet=1
// COMMAND: remark: macro completion kind=6 label=pi insert=pi detail=3.14159... documentation=The constant pi. snippet=0
// COMMAND: remark: macro completion kind=6 label=alpha insert=alpha detail=Greek letter documentation=The Greek letter alpha: the C++ variable alpha.
// COMMAND: remark: macro completion kind=6 label=omega insert=omega detail=Greek letter documentation=The Greek letter omega: the C++ variable omega.

// Completing right after the backslash offers the same, with the operators and
// the brackets; '\upsilon' is not a Greek variable and is not offered.
// BARE: remark: macro completion kind=6 label=cdot insert=cdot detail=a \cdot b documentation=Multiplication.
// BARE: remark: macro completion kind=6 label=times insert=times detail=a \times b documentation=Multiplication.
// BARE: remark: macro completion kind=6 label=left insert=left detail=\left( ... \right) documentation=An opening parenthesis, closed by \right).
// BARE: remark: macro completion kind=6 label=right insert=right detail=\left( ... \right) documentation=The closing parenthesis of a \left( group.
// BARE: remark: macro completion kind=6 label=lambda insert=lambda detail=Greek letter documentation=The Greek letter lambda: the C++ variable lambda.

// A formula that is unfinished around the cursor (the denominator of \frac is
// missing, a '+' dangles) is no error: completion treats it as closed.
// NESTED: remark: macro completion kind=6 label=frac insert=frac
// NESTED: remark: macro completion kind=6 label=sqrt insert=sqrt
// NESTED: remark: macro completion kind=6 label=zeta insert=zeta

// Not after a backslash, the token is a C++ expression: the editor's ordinary
// completion lists the variables (alpha is a parameter), and the macro
// offers no command.
// VARIABLE: COMPLETION: alpha : [#double#]alpha
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -ferror-limit=0 -DCASE_RECOVER -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -ferror-limit=0 -DCASE_RECOVER -Xclang -ast-dump -Xclang -ast-dump-filter=good_and_bad %s 2>/dev/null | FileCheck %s --check-prefix=RECAST

// An undeclared variable drops only its own statement of the recovery: the
// recovery keeps the type double, and the declared variables beside the
// undeclared one (k, and the Greek beta) are parsed under it.
// RECAST: VarDecl {{.*}} good_and_bad 'double'
// RECAST: RecoveryExpr {{.*}} 'double' contains-errors
// RECAST-NEXT: DoExpr {{.*}} 'double'
// RECAST: DeclRefExpr {{.*}}tex.cpp:107:28> 'double' lvalue Var {{.*}} 'k'
// RECAST: DeclRefExpr {{.*}}tex.cpp:107:35> 'double' lvalue Var {{.*}} 'beta'
// RECAST: DoReturnStmt
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_HOVER -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=HOVER --implicit-check-not='remark: macro hover'

#if defined(CASE_HOVER)
constexpr double golden = tex!(\frac{1 + \sqrt{5}}{2});
double area(double d, double b) { return tex!(\frac{\pi}{4} d^2 + b); }
constexpr double half = tex!({\frac{1}{2}} + 1);
#endif

// Hover texts (K9), in the order recorded: each command's documentation over
// its backslash and name; the value of each constant fraction, root, group or
// power that is not the whole formula, in Unicode; and the whole formula over
// the whole argument, with its value when it is constant. An atom (a number,
// a letter, \pi) and a group around one ({5}, {2}, {\pi}) get no value text,
// and neither does a part with a variable (d^2).
// HOVER: tex.cpp:[[# @LINE - 11]]:32:{[[# @LINE - 11]]:32-[[# @LINE - 11]]:37}: remark: macro hover text=A fraction: the numerator a over the denominator b, each in braces. expansion=[[#G:]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 12]]:42:{[[# @LINE - 12]]:42-[[# @LINE - 12]]:47}: remark: macro hover text=The square root of x, in braces. expansion=[[#G]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 13]]:42:{[[# @LINE - 13]]:42-[[# @LINE - 13]]:50}: remark: macro hover text=√5 = 2.23607 expansion=[[#G]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 14]]:37:{[[# @LINE - 14]]:37-[[# @LINE - 14]]:51}: remark: macro hover text=1 + √5 = 3.23607 expansion=[[#G]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 15]]:32:{[[# @LINE - 15]]:32-[[# @LINE - 15]]:54}: remark: macro hover text=(1 + √5) / 2 = 1.61803 expansion=[[#G]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 15]]:47:{[[# @LINE - 15]]:47-[[# @LINE - 15]]:52}: remark: macro hover text=A fraction: the numerator a over the denominator b, each in braces. expansion=[[#A:]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 16]]:53:{[[# @LINE - 16]]:53-[[# @LINE - 16]]:56}: remark: macro hover text=The constant pi. expansion=[[#A]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 17]]:47:{[[# @LINE - 17]]:47-[[# @LINE - 17]]:60}: remark: macro hover text=π / 4 = 0.785398 expansion=[[#A]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 18]]:47:{[[# @LINE - 18]]:47-[[# @LINE - 18]]:68}: remark: macro hover text=(π / 4) d² + b expansion=[[#A]] [-Rmacro-record]

// A group around a node that has its value text gets none of its own: over
// {\frac{1}{2}} only the fraction's 1 / 2 = 0.5, not again over the braces.
// HOVER: tex.cpp:[[# @LINE - 21]]:31:{[[# @LINE - 21]]:31-[[# @LINE - 21]]:36}: remark: macro hover text=A fraction: the numerator a over the denominator b, each in braces. expansion=[[#H:]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 22]]:31:{[[# @LINE - 22]]:31-[[# @LINE - 22]]:42}: remark: macro hover text=1 / 2 = 0.5 expansion=[[#H]] [-Rmacro-record]
// HOVER: tex.cpp:[[# @LINE - 23]]:30:{[[# @LINE - 23]]:30-[[# @LINE - 23]]:47}: remark: macro hover text=1 / 2 + 1 = 1.5 expansion=[[#H]] [-Rmacro-record]
