// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -ferror-limit=0 -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -ferror-limit=0 -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not=fix-it:
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -ferror-limit=0 -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=gravity %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL_AFTER_ROLES -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE2 --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_AFTER -Rmacro-role -Xclang -code-completion-at=%s:60:28 %s -o - 2>&1 | FileCheck %s --check-prefix=AFTER --implicit-check-not=kind=6 --implicit-check-not=COMPLETION:
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_PREFIX -Rmacro-role -Xclang -code-completion-at=%s:64:29 %s -o - 2>&1 | FileCheck %s --check-prefix=PREFIX --implicit-check-not=kind=6 --implicit-check-not=COMPLETION:
// RUN: %python %S/Inputs/gen_large.py qty 200 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// qty! (cxx26/examples/macros/include/qty.h): diagnostics and their fix-its
// (and the ranges of the two dimension notes), token roles, the shape of the
// expansion, completion of the unit symbols, and a large input.

#include <qty.h>

#if defined(CASE_DIAG)

auto unknown = qty!(3 mtr); // expected-error {{unknown unit 'mtr'; did you mean 'm'?}} expected-note@qty.h:* {{unit 'm' declared here}}
auto far_off = qty!(3 parsec); // expected-error {{unknown unit 'parsec'}}
auto added = qty!(3 km + 2 s); // expected-error {{cannot add length and time}} expected-note {{'3 km' is length}} expected-note {{'2 s' is time}}
auto subtracted = qty!(3 km - 2 s); // expected-error {{cannot subtract time from length}} expected-note {{'3 km' is length}} expected-note {{'2 s' is time}}
auto exponent = qty!(3 m^x); // expected-error {{exponent must be an integer}}
auto no_number = qty!(km); // expected-error {{expected a number before unit 'km'}}
auto empty = qty!(); // expected-error {{expression macro 'qty' reported an error}} expected-note@*:* {{constexpr message with tag 'qty': qty! expects a quantity, such as 3 km}} expected-note@*:* 2 {{in call to}}

// More shapes of the same errors.
auto sum_of_three = qty!(1 m + 2 m + 3 kg); // expected-error {{cannot add length and mass}} expected-note {{'1 m + 2 m' is length}} expected-note {{'3 kg' is mass}}
auto compound_name = qty!(1 kg*m + 2 N); // expected-error {{cannot add L M and force}} expected-note {{'1 kg*m' is L M}} expected-note {{'2 N' is force}}
auto two_unknown = qty!(1 mtr + 2 sec); // expected-error {{unknown unit 'mtr'; did you mean 'm'?}} expected-error {{unknown unit 'sec'; did you mean 's'?}} expected-note@qty.h:* {{unit 'm' declared here}} expected-note@qty.h:* {{unit 's' declared here}}
auto dangling_op = qty!(3 m +); // expected-error {{expected a quantity after '+'}}
auto dangling_div = qty!(3 m/); // expected-error {{expected a unit after '/'}}
auto not_a_unit = qty!(3 4); // expected-error {{expected a unit}}
auto bare_exponent = qty!(3 m^); // expected-error {{exponent must be an integer}}
auto huge_exponent = qty!(3 m^100000); // expected-error {{exponent is out of range}}
auto overflow = qty!(1e400 m); // expected-error {{quantity is out of range}}
auto overflow_unit = qty!(1e308 km); // expected-error {{quantity is out of range}}
auto overflow_sum = qty!(1e308 m + 1e308 m); // expected-error {{quantity is out of range}}
auto kilo = qty!(3 kmm); // expected-error {{unknown unit 'kmm'; did you mean 'km'?}} expected-note@qty.h:* {{unit 'km' declared here}}
#elif defined(CASE_VALID)

double gravity() { return qty!(9.81 m/s^2).value; }
double dimensionless() { return qty!(3).value; }
double force() { return qty!(3 kg*m/s^2 + 1 N).value; }

#elif defined(CASE_FAIL)

// The macro reports an error.
auto failed = qty!(3 mtr);

#elif defined(CASE_FAIL_AFTER_ROLES)

// The macro reports an error after it set roles.
auto failed = qty!(3 km + 2 s);

#elif defined(CASE_COMPLETE_AFTER)

auto after_number = qty!(3 );

#elif defined(CASE_COMPLETE_PREFIX)

auto after_prefix = qty!(3 k);

#endif

// The errors are at the user's token; the two dimension notes cover the whole
// term (a range), and the unknown unit carries its fix-it.
// WHERE: qty.cpp:21:23: error: unknown unit 'mtr'; did you mean 'm'?
// WHERE: qty.cpp:22:23: error: unknown unit 'parsec'
// WHERE: qty.cpp:23:24: error: cannot add length and time
// WHERE: qty.cpp:23:19:{23:19-23:23}: note: '3 km' is length
// WHERE: qty.cpp:23:26:{23:26-23:29}: note: '2 s' is time
// WHERE: qty.cpp:24:29: error: cannot subtract time from length
// WHERE: qty.cpp:24:24:{24:24-24:28}: note: '3 km' is length
// WHERE: qty.cpp:24:31:{24:31-24:34}: note: '2 s' is time
// WHERE: qty.cpp:25:26: error: exponent must be an integer
// WHERE: qty.cpp:26:23: error: expected a number before unit 'km'
// WHERE: qty.cpp:30:36: error: cannot add length and mass
// WHERE: qty.cpp:30:26:{30:26-30:35}: note: '1 m + 2 m' is length
// WHERE: qty.cpp:30:38:{30:38-30:42}: note: '3 kg' is mass
// WHERE: qty.cpp:33:29: error: expected a quantity after '+'
// WHERE: qty.cpp:34:29: error: expected a unit after '/'
// WHERE: qty.cpp:35:26: error: expected a unit
// WHERE: qty.cpp:36:30: error: exponent must be an integer
// WHERE: qty.cpp:37:31: error: exponent is out of range
// WHERE: qty.cpp:38:22: error: quantity is out of range
// An unknown unit with a suggestion has a note at the suggested unit's
// declaration in namespace units, after the error.
// WHERE: qty.cpp:41:20: error: unknown unit 'kmm'; did you mean 'km'?
// WHERE: qty.h:79:23: note: unit 'km' declared here

// The fix-its: replace the unknown unit by the near one, for each of them.
// FIXIT: qty.cpp:21:23: error: unknown unit 'mtr'; did you mean 'm'?
// FIXIT: fix-it:"{{.*}}qty.cpp":{21:23-21:26}:"m"
// FIXIT: qty.cpp:32:27: error: unknown unit 'mtr'; did you mean 'm'?
// FIXIT: fix-it:"{{.*}}qty.cpp":{32:27-32:30}:"m"
// FIXIT: qty.cpp:32:35: error: unknown unit 'sec'; did you mean 's'?
// FIXIT: fix-it:"{{.*}}qty.cpp":{32:35-32:38}:"s"
// FIXIT: qty.cpp:41:20: error: unknown unit 'kmm'; did you mean 'km'?
// FIXIT: fix-it:"{{.*}}qty.cpp":{41:20-41:23}:"km"

// The number of each quantity is a number (25), each unit a type (13), each
// operator (the '^' too) an operator_ (20).
// ROLE: qty.cpp:44:32: remark: macro role kind=25 modifiers=0
// ROLE: qty.cpp:44:37: remark: macro role kind=13 modifiers=0
// ROLE: qty.cpp:44:38: remark: macro role kind=20 modifiers=0
// ROLE: qty.cpp:44:39: remark: macro role kind=13 modifiers=0
// ROLE: qty.cpp:44:40: remark: macro role kind=20 modifiers=0
// ROLE: qty.cpp:45:38: remark: macro role kind=25 modifiers=0
// ROLE: qty.cpp:46:30: remark: macro role kind=25 modifiers=0
// A longer one: kg * m / s ^ 2 + N.
// ROLE: qty.cpp:46:32: remark: macro role kind=13 modifiers=0
// ROLE: qty.cpp:46:34: remark: macro role kind=20 modifiers=0
// ROLE: qty.cpp:46:35: remark: macro role kind=13 modifiers=0
// ROLE: qty.cpp:46:36: remark: macro role kind=20 modifiers=0
// ROLE: qty.cpp:46:37: remark: macro role kind=13 modifiers=0
// ROLE: qty.cpp:46:38: remark: macro role kind=20 modifiers=0
// ROLE: qty.cpp:46:41: remark: macro role kind=20 modifiers=0
// ROLE: qty.cpp:46:43: remark: macro role kind=25 modifiers=0
// ROLE: qty.cpp:46:45: remark: macro role kind=13 modifiers=0

// The expansion of qty!(9.81 m/s^2): the quantity of the computed value, and
// nothing else (no do expression: the units are token references, REF below).
// AST: CXXMacroInvocationExpr {{.*}}:'units::quantity<units::dim<1, 0, -2>>'
// AST-NOT: DoExpr
// AST: InitListExpr {{.*}}:'units::quantity<units::dim<1, 0, -2>>'
// AST: value: Float 9.810000e+00

// The macro reports an error: the roles it set are still reported, after the
// error (for a failed unit lookup, only the number before it; the unit named
// by the error has none).
// FAILROLE: qty.cpp:51:22: error: unknown unit 'mtr'; did you mean 'm'?
// FAILROLE: qty.cpp:51:20: remark: macro role kind=25 modifiers=0 expansion=
// FAILROLE2: qty.cpp:56:25: error: cannot add length and time
// FAILROLE2: qty.cpp:56:20: remark: macro role kind=25 modifiers=0 expansion=
// FAILROLE2: qty.cpp:56:22: remark: macro role kind=13 modifiers=0 expansion=
// FAILROLE2: qty.cpp:56:25: remark: macro role kind=20 modifiers=0 expansion=
// FAILROLE2: qty.cpp:56:27: remark: macro role kind=25 modifiers=0 expansion=
// FAILROLE2: qty.cpp:56:29: remark: macro role kind=13 modifiers=0 expansion=

// Completing after 'qty!(3 ' offers every unit, as a value (7) with the name
// as detail and the doc as documentation, and nothing else: no keyword (6)
// and no C++ completion (qty! injects no C++ piece at a unit position); both
// are checked over the whole output.
// AFTER: remark: macro completion kind=7 label=m insert=m detail=metre documentation=The metre, the SI unit of length.
// AFTER: remark: macro completion kind=7 label=km insert=km detail=kilometre documentation=The kilometre: 1000 metres.
// AFTER: remark: macro completion kind=7 label=ms insert=ms detail=millisecond documentation=The millisecond: 0.001 second.
// AFTER: remark: macro completion kind=7 label=kg insert=kg detail=kilogram documentation=The kilogram, the SI unit of mass.
// AFTER: remark: macro completion kind=7 label=Hz insert=Hz detail=hertz documentation=
// AFTER-NOT: reported an error
// AFTER-NOT: error:

// Completing 'qty!(3 k': the same candidates (the editor filters by 'k'); km
// and kg are among them, and the unfinished unit is no error.
// PREFIX: remark: macro completion kind=7 label=km insert=km detail=kilometre
// PREFIX: remark: macro completion kind=7 label=kg insert=kg detail=kilogram
// PREFIX-NOT: unknown unit
// PREFIX-NOT: error:
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=REF --implicit-check-not='remark: macro reference'

// Each unit written refers to its object in namespace units; the macro does
// not rename it through the quantity. The number and the operators have no
// reference (checked over the whole output).
// REF: qty.cpp:44:37:{44:37-44:38}: remark: macro reference entity='units::m' rename=0 expansion=
// REF: qty.cpp:44:39:{44:39-44:40}: remark: macro reference entity='units::s' rename=0 expansion=
// REF: qty.cpp:46:32:{46:32-46:34}: remark: macro reference entity='units::kg' rename=0 expansion=
// REF: qty.cpp:46:35:{46:35-46:36}: remark: macro reference entity='units::m' rename=0 expansion=
// REF: qty.cpp:46:37:{46:37-46:38}: remark: macro reference entity='units::s' rename=0 expansion=
// REF: qty.cpp:46:45:{46:45-46:46}: remark: macro reference entity='units::N' rename=0 expansion=
