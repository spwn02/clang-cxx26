// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note -Wno-unused-value -Wno-vexing-parse %s

// Member templates of a class, redeclared outside of it. The predicate of a function that is declared a second time is the same as the first one
// when it is the same text: what the declaration names and how it is written, not what the translation unit
// makes of it where the function is a template, or is not yet (the declaration in the class has a dependent
// form, and the one outside of it has not). A predicate that is written in a different way, a different
// local class or a different function that is called is not the same one.

// Declared outside of the contract specifiers (a function that a block declares is in the namespace).
struct G { int a = 0; };
struct G2 { int b; };
struct Fr { int v; friend Fr operator+(Fr x, Fr y) { return {x.v + y.v}; } };

struct C {
  template <class T> int default_init_global_1(const T q) pre(do {  G l; do_return q > 0; });
  template <class T> int default_init_global_2(const T q) pre(do {  G l{}; do_return q > 0; });
  template <class T> int default_init_global_3(const T q) pre(do {  G l = {}; do_return q > 0; });
  template <class T> int default_init_global_4(const T q) pre(do {  G l = G(); do_return q > 0; });
  template <class T> int default_init_global_5(const T q) pre(do {  G l = G{}; do_return q > 0; });
  template <class T> int default_init_global_6(const T q) pre(do {  G l(); do_return q > 0; });
  template <class T> int default_init_global_7(const T q) pre(do {  G l; do_return q > 0; });
  template <class T> int default_init_global_8(const T q) pre(do {  G l; do_return q > 0; });
  template <class T> int default_init_global_9(const T q) pre(do {  G l; do_return q > 0; });
  template <class T> int default_init_global_10(const T q) pre(do {  G l; do_return q > 0; });
  template <class T> int default_init_global_11(const T q) pre(do {  G l; do_return q > 0; });
  template <class T> int default_init_global_12(const T q) pre(do {  G l{}; do_return q > 0; });
  template <class T> int default_init_global_13(const T q) pre(do {  G l{}; do_return q > 0; });
  template <class T> int default_init_global_14(const T q) pre(do {  G l{}; do_return q > 0; });
  template <class T> int default_init_global_15(const T q) pre(do {  G l{}; do_return q > 0; });
  template <class T> int default_init_global_16(const T q) pre(do {  G l = {}; do_return q > 0; });
  template <class T> int default_init_global_17(const T q) pre(do {  G l = {}; do_return q > 0; });
  template <class T> int default_init_global_18(const T q) pre(do {  G l = {}; do_return q > 0; });
  template <class T> int default_init_global_19(const T q) pre(do {  G l = G(); do_return q > 0; });
  template <class T> int default_init_global_20(const T q) pre(do {  G l = G(); do_return q > 0; });
  template <class T> int default_init_global_21(const T q) pre(do {  G l = G{}; do_return q > 0; });
  template <class T> int default_init_22(const T q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  template <class T> int default_init_23(const T q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; });
  template <class T> int default_init_24(const T q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; });
  template <class T> int default_init_25(const T q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; });
  template <class T> int default_init_26(const T q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; });
  template <class T> int default_init_27(const T q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  template <class T> int default_init_28(const T q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  template <class T> int default_init_29(const T q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  template <class T> int default_init_30(const T q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  template <class T> int default_init_31(const T q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; });
  template <class T> int default_init_32(const T q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; });
  template <class T> int default_init_33(const T q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; });
  template <class T> int default_init_34(const T q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; });
  template <class T> int default_init_35(const T q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; });
  template <class T> int default_init_36(const T q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; });
  template <class T> int one_argument_37(const T q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; });
  template <class T> int one_argument_38(const T q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; });
  template <class T> int one_argument_39(const T q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; });
  template <class T> int one_argument_40(const T q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; });
  template <class T> int one_argument_41(const T q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; });
  template <class T> int one_argument_42(const T q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; });
  template <class T> int one_argument_43(const T q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; });
  template <class T> int one_argument_44(const T q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; });
  template <class T> int one_argument_45(const T q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; });
  template <class T> int one_argument_46(const T q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; });
  template <class T> int initialization_47(const T q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; });
  template <class T> int initialization_48(const T q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; });
  template <class T> int initialization_49(const T q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; });
  template <class T> int initialization_50(const T q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; });
  template <class T> int initialization_51(const T q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; });
  template <class T> int initialization_52(const T q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; });
  template <class T> int initialization_53(const T q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; });
  template <class T> int initialization_54(const T q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; });
  template <class T> int initialization_55(const T q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; });
  template <class T> int initialization_56(const T q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; });
  template <class T> int two_arguments_57(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L{1, 2}; do_return q > 0; });
  template <class T> int two_arguments_58(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L({1, 2}); do_return q > 0; });
  template <class T> int two_arguments_59(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L(1, 2); do_return q > 0; });
  template <class T> int two_arguments_60(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L{1, 2}; do_return q > 0; });
  template <class T> int two_arguments_61(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L{1, 2}; do_return q > 0; });
  template <class T> int two_arguments_62(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L({1, 2}); do_return q > 0; });
  template <class T> int aggregate_braces_63(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{1, 2}; do_return q > 0; });
  template <class T> int aggregate_braces_64(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{{1, 2}}; do_return q > 0; });
  template <class T> int aggregate_braces_65(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{P{1, 2}}; do_return q > 0; });
  template <class T> int aggregate_braces_66(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{1, 2}; do_return q > 0; });
  template <class T> int aggregate_braces_67(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{1, 2}; do_return q > 0; });
  template <class T> int aggregate_braces_68(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{{1, 2}}; do_return q > 0; });
  template <class T> int default_argument_69(const T q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1); do_return q > 0; });
  template <class T> int default_argument_70(const T q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1, 2); do_return q > 0; });
  template <class T> int default_argument_71(const T q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1); do_return q > 0; });
  template <class T> int member_operator_72(const T q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a + b; do_return q > 0; });
  template <class T> int member_operator_73(const T q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a.operator+(b); do_return q > 0; });
  template <class T> int member_operator_74(const T q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a + b; do_return q > 0; });
  template <class T> int friend_operator_75(const T q) pre(do { Fr a{1}, b{2}; a + b; do_return q > 0; });
  template <class T> int friend_operator_76(const T q) pre(do { Fr a{1}, b{2}; operator+(a, b); do_return q > 0; });
  template <class T> int friend_operator_77(const T q) pre(do { Fr a{1}, b{2}; a + b; do_return q > 0; });
  template <class T> int increment_78(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; });
  template <class T> int increment_79(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; });
  template <class T> int increment_80(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; });
  template <class T> int increment_81(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; });
  template <class T> int increment_82(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; });
  template <class T> int increment_83(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; });
  template <class T> int increment_84(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; });
  template <class T> int increment_85(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; });
  template <class T> int increment_86(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; });
  template <class T> int increment_87(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; });
  template <class T> int same_argument_88(const T q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; A(1); do_return q > 0; });
  template <class T> int same_argument_89(const T q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; B(1); do_return q > 0; });
  template <class T> int same_argument_90(const T q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; A(1); do_return q > 0; });
  template <class T> int already_that_type_91(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)x; do_return q > 0; });
  template <class T> int already_that_type_92(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A(x); do_return q > 0; });
  template <class T> int already_that_type_93(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A{x}; do_return q > 0; });
  template <class T> int already_that_type_94(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)x; do_return q > 0; });
  template <class T> int already_that_type_95(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)x; do_return q > 0; });
  template <class T> int already_that_type_96(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A(x); do_return q > 0; });
  template <class T> int member_name_97(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f(); do_return q > 0; });
  template <class T> int member_name_98(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.g(); do_return q > 0; });
  template <class T> int member_name_99(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f() + 1; do_return q > 0; });
  template <class T> int member_name_100(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f(); do_return q > 0; });
  template <class T> int member_name_101(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f(); do_return q > 0; });
  template <class T> int member_name_102(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.g(); do_return q > 0; });
  template <class T> int member_overloads_103(const T q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1); do_return q > 0; });
  template <class T> int member_overloads_104(const T q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1L); do_return q > 0; });
  template <class T> int member_overloads_105(const T q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1); do_return q > 0; });
  template <class T> int block_function_106(const T q) pre(do {  G l(); do_return q > 0; });
  template <class T> int block_function_107(const T q) pre(do {  G2 l2(); do_return q > 0; });
  template <class T> int block_function_108(const T q) pre(do {  G m(); do_return q > 0; });
  template <class T> int block_function_109(const T q) pre(do {  G l(int); do_return q > 0; });
  template <class T> int block_function_110(const T q) pre(do {  G l(); do_return q > 0; });
  template <class T> int block_function_111(const T q) pre(do {  G l(); do_return q > 0; });
  template <class T> int block_function_112(const T q) pre(do {  G l(); do_return q > 0; });
  template <class T> int block_function_113(const T q) pre(do {  G2 l2(); do_return q > 0; });
  template <class T> int block_function_114(const T q) pre(do {  G2 l2(); do_return q > 0; });
  template <class T> int block_function_115(const T q) pre(do {  G m(); do_return q > 0; });
  template <class T> int local_method_parameter_116(const T q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; });
  template <class T> int local_method_parameter_117(const T q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; });
  template <class T> int local_method_parameter_118(const T q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; });
  template <class T> int local_method_parameter_119(const T q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; });
  template <class T> int local_method_parameter_120(const T q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; });
  template <class T> int local_method_parameter_121(const T q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; });
  template <class T> int local_method_parameter_122(const T q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; });
  template <class T> int local_method_parameter_123(const T q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; });
  template <class T> int local_method_parameter_124(const T q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; });
  template <class T> int local_method_parameter_125(const T q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; });
  template <class T> int member_field_126(const T q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.a; do_return q > 0; });
  template <class T> int member_field_127(const T q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.b; do_return q > 0; });
  template <class T> int member_field_128(const T q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.a; do_return q > 0; });
  template <class T> int member_function_name_129(const T q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::g(1); do_return q > 0; });
  template <class T> int member_function_name_130(const T q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::h(1); do_return q > 0; });
  template <class T> int member_function_name_131(const T q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::g(1); do_return q > 0; });
  template <class T> int member_access_132(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  template <class T> int member_access_133(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; });
  template <class T> int member_access_134(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; });
  template <class T> int member_access_135(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; });
  template <class T> int member_access_136(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; });
  template <class T> int member_access_137(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  template <class T> int member_access_138(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  template <class T> int member_access_139(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  template <class T> int member_access_140(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  template <class T> int member_access_141(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; });
  template <class T> int member_access_142(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; });
  template <class T> int member_access_143(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; });
  template <class T> int member_access_144(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; });
  template <class T> int member_access_145(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; });
  template <class T> int member_access_146(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; });
  template <class T> int copy_list_147(const T q) pre(do { struct L { int a; }; L l{}; do_return q > 0; });
  template <class T> int copy_list_148(const T q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; });
  template <class T> int copy_list_149(const T q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; });
  template <class T> int copy_list_150(const T q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; });
  template <class T> int copy_list_151(const T q) pre(do { struct L { int a; }; L l{}; do_return q > 0; });
  template <class T> int copy_list_152(const T q) pre(do { struct L { int a; }; L l{}; do_return q > 0; });
  template <class T> int copy_list_153(const T q) pre(do { struct L { int a; }; L l{}; do_return q > 0; });
  template <class T> int copy_list_154(const T q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; });
  template <class T> int copy_list_155(const T q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; });
  template <class T> int copy_list_156(const T q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; });
  template <class T> int different_classes_157(const T q) pre(do { struct L { int a; }; L l{1};  do_return q > 0; });
  template <class T> int different_classes_158(const T q) pre(do { struct L { int a; }; L l{1};  do_return q > 0; });
};

template <class T> int C::default_init_global_1(const T q) pre(do {  G l; do_return q > 0; }) { return q; }
template <class T> int C::default_init_global_2(const T q) pre(do {  G l{}; do_return q > 0; }) { return q; }
template <class T> int C::default_init_global_3(const T q) pre(do {  G l = {}; do_return q > 0; }) { return q; }
template <class T> int C::default_init_global_4(const T q) pre(do {  G l = G(); do_return q > 0; }) { return q; }
template <class T> int C::default_init_global_5(const T q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }
template <class T> int C::default_init_global_6(const T q) pre(do {  G l(); do_return q > 0; }) { return q; }
template <class T> int C::default_init_global_7(const T q) pre(do {  G l{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_8(const T q) pre(do {  G l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_9(const T q) pre(do {  G l = G(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_10(const T q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_11(const T q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_12(const T q) pre(do {  G l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_13(const T q) pre(do {  G l = G(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_14(const T q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_15(const T q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_16(const T q) pre(do {  G l = G(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_17(const T q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_18(const T q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_19(const T q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_20(const T q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_global_21(const T q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_22(const T q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; }) { return q; }
template <class T> int C::default_init_23(const T q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; }) { return q; }
template <class T> int C::default_init_24(const T q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; }) { return q; }
template <class T> int C::default_init_25(const T q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; }) { return q; }
template <class T> int C::default_init_26(const T q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }
template <class T> int C::default_init_27(const T q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_28(const T q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_29(const T q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_30(const T q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_31(const T q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_32(const T q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_33(const T q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_34(const T q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_35(const T q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_init_36(const T q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::one_argument_37(const T q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; }) { return q; }
template <class T> int C::one_argument_38(const T q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; }) { return q; }
template <class T> int C::one_argument_39(const T q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; }) { return q; }
template <class T> int C::one_argument_40(const T q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; }) { return q; }
template <class T> int C::one_argument_41(const T q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::one_argument_42(const T q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::one_argument_43(const T q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::one_argument_44(const T q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::one_argument_45(const T q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::one_argument_46(const T q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::initialization_47(const T q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; }) { return q; }
template <class T> int C::initialization_48(const T q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; }) { return q; }
template <class T> int C::initialization_49(const T q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; }) { return q; }
template <class T> int C::initialization_50(const T q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; }) { return q; }
template <class T> int C::initialization_51(const T q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::initialization_52(const T q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::initialization_53(const T q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::initialization_54(const T q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::initialization_55(const T q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::initialization_56(const T q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::two_arguments_57(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L{1, 2}; do_return q > 0; }) { return q; }
template <class T> int C::two_arguments_58(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L({1, 2}); do_return q > 0; }) { return q; }
template <class T> int C::two_arguments_59(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L(1, 2); do_return q > 0; }) { return q; }
template <class T> int C::two_arguments_60(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L({1, 2}); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::two_arguments_61(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L(1, 2); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::two_arguments_62(const T q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L(1, 2); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::aggregate_braces_63(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{1, 2}; do_return q > 0; }) { return q; }
template <class T> int C::aggregate_braces_64(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{{1, 2}}; do_return q > 0; }) { return q; }
template <class T> int C::aggregate_braces_65(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{P{1, 2}}; do_return q > 0; }) { return q; }
template <class T> int C::aggregate_braces_66(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{{1, 2}}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::aggregate_braces_67(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{P{1, 2}}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::aggregate_braces_68(const T q) pre(do { struct P { int x, y; }; struct L { P p; }; L{P{1, 2}}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::default_argument_69(const T q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1); do_return q > 0; }) { return q; }
template <class T> int C::default_argument_70(const T q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1, 2); do_return q > 0; }) { return q; }
template <class T> int C::default_argument_71(const T q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1, 2); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_operator_72(const T q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a + b; do_return q > 0; }) { return q; }
template <class T> int C::member_operator_73(const T q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a.operator+(b); do_return q > 0; }) { return q; }
template <class T> int C::member_operator_74(const T q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a.operator+(b); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::friend_operator_75(const T q) pre(do { Fr a{1}, b{2}; a + b; do_return q > 0; }) { return q; }
template <class T> int C::friend_operator_76(const T q) pre(do { Fr a{1}, b{2}; operator+(a, b); do_return q > 0; }) { return q; }
template <class T> int C::friend_operator_77(const T q) pre(do { Fr a{1}, b{2}; operator+(a, b); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::increment_78(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; }) { return q; }
template <class T> int C::increment_79(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; }) { return q; }
template <class T> int C::increment_80(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; }) { return q; }
template <class T> int C::increment_81(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; }) { return q; }
template <class T> int C::increment_82(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::increment_83(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::increment_84(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::increment_85(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::increment_86(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::increment_87(const T q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::same_argument_88(const T q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; A(1); do_return q > 0; }) { return q; }
template <class T> int C::same_argument_89(const T q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; B(1); do_return q > 0; }) { return q; }
template <class T> int C::same_argument_90(const T q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; B(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::already_that_type_91(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)x; do_return q > 0; }) { return q; }
template <class T> int C::already_that_type_92(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A(x); do_return q > 0; }) { return q; }
template <class T> int C::already_that_type_93(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A{x}; do_return q > 0; }) { return q; }
template <class T> int C::already_that_type_94(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A(x); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::already_that_type_95(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A{x}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::already_that_type_96(const T q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A{x}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_name_97(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f(); do_return q > 0; }) { return q; }
template <class T> int C::member_name_98(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.g(); do_return q > 0; }) { return q; }
template <class T> int C::member_name_99(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f() + 1; do_return q > 0; }) { return q; }
template <class T> int C::member_name_100(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.g(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_name_101(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f() + 1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_name_102(const T q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f() + 1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_overloads_103(const T q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1); do_return q > 0; }) { return q; }
template <class T> int C::member_overloads_104(const T q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1L); do_return q > 0; }) { return q; }
template <class T> int C::member_overloads_105(const T q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1L); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::block_function_106(const T q) pre(do {  G l(); do_return q > 0; }) { return q; }
template <class T> int C::block_function_107(const T q) pre(do {  G2 l2(); do_return q > 0; }) { return q; }
template <class T> int C::block_function_108(const T q) pre(do {  G m(); do_return q > 0; }) { return q; }
template <class T> int C::block_function_109(const T q) pre(do {  G l(int); do_return q > 0; }) { return q; }
template <class T> int C::block_function_110(const T q) pre(do {  G2 l2(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::block_function_111(const T q) pre(do {  G m(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::block_function_112(const T q) pre(do {  G l(int); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::block_function_113(const T q) pre(do {  G m(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::block_function_114(const T q) pre(do {  G l(int); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::block_function_115(const T q) pre(do {  G l(int); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::local_method_parameter_116(const T q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }
template <class T> int C::local_method_parameter_117(const T q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; }) { return q; }
template <class T> int C::local_method_parameter_118(const T q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; }) { return q; }
template <class T> int C::local_method_parameter_119(const T q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }
template <class T> int C::local_method_parameter_120(const T q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::local_method_parameter_121(const T q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::local_method_parameter_122(const T q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::local_method_parameter_123(const T q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::local_method_parameter_124(const T q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::local_method_parameter_125(const T q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_field_126(const T q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.a; do_return q > 0; }) { return q; }
template <class T> int C::member_field_127(const T q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.b; do_return q > 0; }) { return q; }
template <class T> int C::member_field_128(const T q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.b; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_function_name_129(const T q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::g(1); do_return q > 0; }) { return q; }
template <class T> int C::member_function_name_130(const T q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::h(1); do_return q > 0; }) { return q; }
template <class T> int C::member_function_name_131(const T q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::h(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_132(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; }) { return q; }
template <class T> int C::member_access_133(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; }) { return q; }
template <class T> int C::member_access_134(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; }) { return q; }
template <class T> int C::member_access_135(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; }) { return q; }
template <class T> int C::member_access_136(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }
template <class T> int C::member_access_137(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_138(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_139(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_140(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_141(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_142(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_143(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_144(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_145(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::member_access_146(const T q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::copy_list_147(const T q) pre(do { struct L { int a; }; L l{}; do_return q > 0; }) { return q; }
template <class T> int C::copy_list_148(const T q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; }) { return q; }
template <class T> int C::copy_list_149(const T q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; }) { return q; }
template <class T> int C::copy_list_150(const T q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; }) { return q; }
template <class T> int C::copy_list_151(const T q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::copy_list_152(const T q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::copy_list_153(const T q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::copy_list_154(const T q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::copy_list_155(const T q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::copy_list_156(const T q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::different_classes_157(const T q) pre(do { struct L { int b; }; L l{1};  do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
template <class T> int C::different_classes_158(const T q) pre(do { struct L { int a; }; L l{1};  do_return q > 0; }) { return q; }
