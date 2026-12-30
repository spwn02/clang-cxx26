// The number of cases of a match is not limited by the stack of the compiler,
// and the size of the code is not exponential in it.

// RUN: rm -rf %t && split-file %s %t
// RUN: %python %t/generate.py %t
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O0 -emit-llvm -o - %t/literals.cpp | FileCheck %s --check-prefix=LITERALS
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O2 -emit-llvm -o /dev/null %t/literals.cpp
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O0 -emit-llvm -o - %t/states.cpp | FileCheck %s --check-prefix=STATES
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O2 -emit-llvm -o /dev/null %t/states.cpp
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O0 -fcxx-exceptions -fexceptions -emit-llvm -o - %t/guards.cpp | FileCheck %s --check-prefix=GUARDS
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O2 -fcxx-exceptions -fexceptions -emit-llvm -o /dev/null %t/guards.cpp
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O0 -emit-llvm -o - %t/order.cpp | FileCheck %s --check-prefix=ORDER

// LITERALS-LABEL: define dso_local noundef i32 @_Z7numbersi(
// LITERALS: switch i32 %match.value, label
// LITERALS-NEXT: i32 0, label
// LITERALS: i32 4095, label
// LITERALS-NEXT: ]
// LITERALS-LABEL: define dso_local void @_Z9statementi(
// LITERALS: switch i32 %match.value, label
// LITERALS: i32 1023, label
// Each of the literals is compared once.
// LITERALS-LABEL: define dso_local noundef i32 @_Z8floatingd(
// LITERALS-COUNT-1024: fcmp oeq double
// LITERALS-NOT: fcmp
// LITERALS-LABEL: define dso_local noundef i32 @_Z5pairs4Pair(
// LITERALS: ret i32

// STATES-LABEL: define dso_local noundef i32 @_Z10enumerator1E(
// STATES: switch i32 %match.value, label
// STATES: i32 1023, label
// STATES-LABEL: define dso_local noundef i32 @_Z10exhaustiveRK3Adt(
// STATES: switch i32 %match.index, label
// STATES: i32 1023, label
// STATES-LABEL: define dso_local noundef i32 @_Z8wildcardRK3Adt(
// STATES: switch i32 %match.index, label
// STATES: i32 511, label

// GUARDS-LABEL: define dso_local noundef i32 @_Z7guardedi(
// GUARDS-COUNT-1024: call noundef zeroext i1 @_Z5guardi(
// GUARDS-NOT: call {{.*}}@_Z5guardi(
// GUARDS-LABEL: define dso_local noundef i32 @_Z8bindingsi(
// GUARDS-COUNT-1024: call noundef zeroext i1 @_Z5guardi(
// GUARDS-NOT: call {{.*}}@_Z5guardi(
// Each case has two rows here, and its guard is evaluated for the first one
// that matches only.
// GUARDS-LABEL: define dso_local noundef i32 @_Z11guardedPair4Pair(
// GUARDS: ret i32
// GUARDS-LABEL: define dso_local noundef i32 @_Z8cleanupsi(
// GUARDS: ret i32

// The cases keep their order: the first of the equal ones is selected.
// ORDER-LABEL: define dso_local noundef i32 @_Z5orderd(
// ORDER: fcmp oeq double %{{.*}}, 5.000000e-01
// ORDER: store i32 0,
// ORDER: fcmp oeq double %{{.*}}, 1.500000e+00
// ORDER: store i32 1,
// ORDER: fcmp oeq double %{{.*}}, 5.000000e-01
// ORDER: store i32 2,

//--- order.cpp
int order(double x) { return match (x) { case 0.5 => 0; case 1.5 => 1; case 0.5 => 2; case _ => 3; }; }

//--- generate.py
import sys


def function(head, cases):
    return head + " { return match (x) {\n" + "\n".join(cases) + "\n}; }\n"


def write(name, *parts):
    with open(sys.argv[1] + "/" + name, "w") as file:
        file.write("".join(parts))


many = range(1024)
other = ["case _ => -1;"]
pair = "struct Pair { double a; int b; };\n"

write(
    "literals.cpp",
    function("int numbers(int x)", [f"case {i} => {i};" for i in range(4096)] + other),
    "int sink;\nvoid statement(int x) { match (x) {\n",
    "\n".join(f"case {i} => {{ sink = {i}; }}" for i in many),
    "\ncase _ => { }\n}; }\n",
    function("int floating(double x)", [f"case {i}.5 => {i};" for i in many] + other),
    pair,
    function("int pairs(Pair x)", [f"case [{i}.5, {i + 1}] => {i};" for i in many] + other),
)

write(
    "states.cpp",
    "enum class E { " + ", ".join(f"e{i}" for i in many) + " };\n",
    function("int enumerator(E x)", [f"case E::e{i} => {i};" for i in many]),
    """namespace std {
template <class T> struct alternative_traits;
struct alternative_info {
  decltype(^^int) info = {};
  bool empty = false;
  consteval alternative_info(decltype(^^int) info = {}, bool empty = false) : info(info), empty(empty) {}
};
}
struct Adt { unsigned tag; int payload; };
template <> struct std::alternative_traits<Adt> {
  static constexpr bool has_residual_states = false;
  static constexpr alternative_info alternatives[] = {""" + ", ".join(["^^int"] * 1024) + """};
  enum class state { """ + ", ".join(f"n{i}" for i in many) + """ };
  static constexpr state index(const Adt &a) noexcept { return state(a.tag); }
  template <state S> static constexpr const int &get(const Adt &a) { return a.payload; }
};
""",
    function("int exhaustive(const Adt &x)", [f"case {{ .n{i}: auto v }} => v + {i};" for i in many]),
    function("int wildcard(const Adt &x)", [f"case {{ .n{i}: auto v }} => v + {i};" for i in range(512)] + other),
)

write(
    "guards.cpp",
    "bool guard(int);\nstruct Object { Object(int); ~Object(); int value; };\n" + pair,
    function("int guarded(int x)", [f"case {i} if (guard({i})) => {i};" for i in many] + other),
    function("int bindings(int x)", [f"case auto v if (guard(v + {i})) => v;" for i in many] + other),
    function(
        "int guardedPair(Pair x)",
        [f"case [{i}.5, {i % 5} or {i % 7 + 5}] if (guard({i})) => {i};" for i in many] + other,
    ),
    function(
        "int cleanups(int x)",
        [f"case {i} if (Object({i}).value) => Object({i}).value;" for i in many] + other,
    ),
)
