// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note -Wno-unused-value -Wno-vexing-parse %s

// Members of a class that is not a template, redeclared outside of it. The predicate of a function that is declared a second time is the same as the first one
// when it is the same text: what the declaration names and how it is written, not what the translation unit
// makes of it where the function is a template, or is not yet (the declaration in the class has a dependent
// form, and the one outside of it has not). A predicate that is written in a different way, a different
// local class or a different function that is called is not the same one.

// Declared outside of the contract specifiers (a function that a block declares is in the namespace).
struct G { int a = 0; };
struct G2 { int b; };
struct Fr { int v; friend Fr operator+(Fr x, Fr y) { return {x.v + y.v}; } };

struct C {
  int default_init_global_1(const int q) pre(do {  G l; do_return q > 0; });
  int default_init_global_2(const int q) pre(do {  G l{}; do_return q > 0; });
  int default_init_global_3(const int q) pre(do {  G l = {}; do_return q > 0; });
  int default_init_global_4(const int q) pre(do {  G l = G(); do_return q > 0; });
  int default_init_global_5(const int q) pre(do {  G l = G{}; do_return q > 0; });
  int default_init_global_6(const int q) pre(do {  G l(); do_return q > 0; });
  int default_init_global_7(const int q) pre(do {  G l; do_return q > 0; });
  int default_init_global_8(const int q) pre(do {  G l; do_return q > 0; });
  int default_init_global_9(const int q) pre(do {  G l; do_return q > 0; });
  int default_init_global_10(const int q) pre(do {  G l; do_return q > 0; });
  int default_init_global_11(const int q) pre(do {  G l; do_return q > 0; });
  int default_init_global_12(const int q) pre(do {  G l{}; do_return q > 0; });
  int default_init_global_13(const int q) pre(do {  G l{}; do_return q > 0; });
  int default_init_global_14(const int q) pre(do {  G l{}; do_return q > 0; });
  int default_init_global_15(const int q) pre(do {  G l{}; do_return q > 0; });
  int default_init_global_16(const int q) pre(do {  G l = {}; do_return q > 0; });
  int default_init_global_17(const int q) pre(do {  G l = {}; do_return q > 0; });
  int default_init_global_18(const int q) pre(do {  G l = {}; do_return q > 0; });
  int default_init_global_19(const int q) pre(do {  G l = G(); do_return q > 0; });
  int default_init_global_20(const int q) pre(do {  G l = G(); do_return q > 0; });
  int default_init_global_21(const int q) pre(do {  G l = G{}; do_return q > 0; });
  int default_init_22(const int q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  int default_init_23(const int q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; });
  int default_init_24(const int q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; });
  int default_init_25(const int q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; });
  int default_init_26(const int q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; });
  int default_init_27(const int q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  int default_init_28(const int q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  int default_init_29(const int q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  int default_init_30(const int q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; });
  int default_init_31(const int q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; });
  int default_init_32(const int q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; });
  int default_init_33(const int q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; });
  int default_init_34(const int q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; });
  int default_init_35(const int q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; });
  int default_init_36(const int q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; });
  int one_argument_37(const int q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; });
  int one_argument_38(const int q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; });
  int one_argument_39(const int q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; });
  int one_argument_40(const int q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; });
  int one_argument_41(const int q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; });
  int one_argument_42(const int q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; });
  int one_argument_43(const int q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; });
  int one_argument_44(const int q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; });
  int one_argument_45(const int q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; });
  int one_argument_46(const int q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; });
  int initialization_47(const int q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; });
  int initialization_48(const int q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; });
  int initialization_49(const int q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; });
  int initialization_50(const int q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; });
  int initialization_51(const int q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; });
  int initialization_52(const int q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; });
  int initialization_53(const int q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; });
  int initialization_54(const int q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; });
  int initialization_55(const int q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; });
  int initialization_56(const int q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; });
  int two_arguments_57(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L{1, 2}; do_return q > 0; });
  int two_arguments_58(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L({1, 2}); do_return q > 0; });
  int two_arguments_59(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L(1, 2); do_return q > 0; });
  int two_arguments_60(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L{1, 2}; do_return q > 0; });
  int two_arguments_61(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L{1, 2}; do_return q > 0; });
  int two_arguments_62(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L({1, 2}); do_return q > 0; });
  int aggregate_braces_63(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{1, 2}; do_return q > 0; });
  int aggregate_braces_64(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{{1, 2}}; do_return q > 0; });
  int aggregate_braces_65(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{P{1, 2}}; do_return q > 0; });
  int aggregate_braces_66(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{1, 2}; do_return q > 0; });
  int aggregate_braces_67(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{1, 2}; do_return q > 0; });
  int aggregate_braces_68(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{{1, 2}}; do_return q > 0; });
  int default_argument_69(const int q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1); do_return q > 0; });
  int default_argument_70(const int q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1, 2); do_return q > 0; });
  int default_argument_71(const int q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1); do_return q > 0; });
  int member_operator_72(const int q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a + b; do_return q > 0; });
  int member_operator_73(const int q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a.operator+(b); do_return q > 0; });
  int member_operator_74(const int q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a + b; do_return q > 0; });
  int friend_operator_75(const int q) pre(do { Fr a{1}, b{2}; a + b; do_return q > 0; });
  int friend_operator_76(const int q) pre(do { Fr a{1}, b{2}; operator+(a, b); do_return q > 0; });
  int friend_operator_77(const int q) pre(do { Fr a{1}, b{2}; a + b; do_return q > 0; });
  int increment_78(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; });
  int increment_79(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; });
  int increment_80(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; });
  int increment_81(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; });
  int increment_82(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; });
  int increment_83(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; });
  int increment_84(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; });
  int increment_85(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; });
  int increment_86(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; });
  int increment_87(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; });
  int same_argument_88(const int q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; A(1); do_return q > 0; });
  int same_argument_89(const int q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; B(1); do_return q > 0; });
  int same_argument_90(const int q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; A(1); do_return q > 0; });
  int already_that_type_91(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)x; do_return q > 0; });
  int already_that_type_92(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A(x); do_return q > 0; });
  int already_that_type_93(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A{x}; do_return q > 0; });
  int already_that_type_94(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)x; do_return q > 0; });
  int already_that_type_95(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)x; do_return q > 0; });
  int already_that_type_96(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A(x); do_return q > 0; });
  int member_name_97(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f(); do_return q > 0; });
  int member_name_98(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.g(); do_return q > 0; });
  int member_name_99(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f() + 1; do_return q > 0; });
  int member_name_100(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f(); do_return q > 0; });
  int member_name_101(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f(); do_return q > 0; });
  int member_name_102(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.g(); do_return q > 0; });
  int member_overloads_103(const int q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1); do_return q > 0; });
  int member_overloads_104(const int q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1L); do_return q > 0; });
  int member_overloads_105(const int q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1); do_return q > 0; });
  int block_function_106(const int q) pre(do {  G l(); do_return q > 0; });
  int block_function_107(const int q) pre(do {  G2 l2(); do_return q > 0; });
  int block_function_108(const int q) pre(do {  G m(); do_return q > 0; });
  int block_function_109(const int q) pre(do {  G l(int); do_return q > 0; });
  int block_function_110(const int q) pre(do {  G l(); do_return q > 0; });
  int block_function_111(const int q) pre(do {  G l(); do_return q > 0; });
  int block_function_112(const int q) pre(do {  G l(); do_return q > 0; });
  int block_function_113(const int q) pre(do {  G2 l2(); do_return q > 0; });
  int block_function_114(const int q) pre(do {  G2 l2(); do_return q > 0; });
  int block_function_115(const int q) pre(do {  G m(); do_return q > 0; });
  int local_method_parameter_116(const int q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; });
  int local_method_parameter_117(const int q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; });
  int local_method_parameter_118(const int q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; });
  int local_method_parameter_119(const int q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; });
  int local_method_parameter_120(const int q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; });
  int local_method_parameter_121(const int q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; });
  int local_method_parameter_122(const int q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; });
  int local_method_parameter_123(const int q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; });
  int local_method_parameter_124(const int q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; });
  int local_method_parameter_125(const int q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; });
  int member_field_126(const int q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.a; do_return q > 0; });
  int member_field_127(const int q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.b; do_return q > 0; });
  int member_field_128(const int q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.a; do_return q > 0; });
  int member_function_name_129(const int q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::g(1); do_return q > 0; });
  int member_function_name_130(const int q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::h(1); do_return q > 0; });
  int member_function_name_131(const int q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::g(1); do_return q > 0; });
  int member_access_132(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  int member_access_133(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; });
  int member_access_134(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; });
  int member_access_135(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; });
  int member_access_136(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; });
  int member_access_137(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  int member_access_138(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  int member_access_139(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  int member_access_140(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; });
  int member_access_141(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; });
  int member_access_142(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; });
  int member_access_143(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; });
  int member_access_144(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; });
  int member_access_145(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; });
  int member_access_146(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; });
  int copy_list_147(const int q) pre(do { struct L { int a; }; L l{}; do_return q > 0; });
  int copy_list_148(const int q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; });
  int copy_list_149(const int q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; });
  int copy_list_150(const int q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; });
  int copy_list_151(const int q) pre(do { struct L { int a; }; L l{}; do_return q > 0; });
  int copy_list_152(const int q) pre(do { struct L { int a; }; L l{}; do_return q > 0; });
  int copy_list_153(const int q) pre(do { struct L { int a; }; L l{}; do_return q > 0; });
  int copy_list_154(const int q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; });
  int copy_list_155(const int q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; });
  int copy_list_156(const int q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; });
  int different_classes_157(const int q) pre(do { struct L { int a; }; L l{1};  do_return q > 0; });
  int different_classes_158(const int q) pre(do { struct L { int a; }; L l{1};  do_return q > 0; });
};

int C::default_init_global_1(const int q) pre(do {  G l; do_return q > 0; }) { return q; }
int C::default_init_global_2(const int q) pre(do {  G l{}; do_return q > 0; }) { return q; }
int C::default_init_global_3(const int q) pre(do {  G l = {}; do_return q > 0; }) { return q; }
int C::default_init_global_4(const int q) pre(do {  G l = G(); do_return q > 0; }) { return q; }
int C::default_init_global_5(const int q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }
int C::default_init_global_6(const int q) pre(do {  G l(); do_return q > 0; }) { return q; }
int C::default_init_global_7(const int q) pre(do {  G l{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_8(const int q) pre(do {  G l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_9(const int q) pre(do {  G l = G(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_10(const int q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_11(const int q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_12(const int q) pre(do {  G l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_13(const int q) pre(do {  G l = G(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_14(const int q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_15(const int q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_16(const int q) pre(do {  G l = G(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_17(const int q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_18(const int q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_19(const int q) pre(do {  G l = G{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_20(const int q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_global_21(const int q) pre(do {  G l(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_22(const int q) pre(do { struct L { int a = 0; }; L l; do_return q > 0; }) { return q; }
int C::default_init_23(const int q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; }) { return q; }
int C::default_init_24(const int q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; }) { return q; }
int C::default_init_25(const int q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; }) { return q; }
int C::default_init_26(const int q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }
int C::default_init_27(const int q) pre(do { struct L { int a = 0; }; L l{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_28(const int q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_29(const int q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_30(const int q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_31(const int q) pre(do { struct L { int a = 0; }; L l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_32(const int q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_33(const int q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_34(const int q) pre(do { struct L { int a = 0; }; L l = L(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_35(const int q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_init_36(const int q) pre(do { struct L { int a = 0; }; L l = L{}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::one_argument_37(const int q) pre(do { struct L { L(int) {} }; L(1); do_return q > 0; }) { return q; }
int C::one_argument_38(const int q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; }) { return q; }
int C::one_argument_39(const int q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; }) { return q; }
int C::one_argument_40(const int q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; }) { return q; }
int C::one_argument_41(const int q) pre(do { struct L { L(int) {} }; L{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::one_argument_42(const int q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::one_argument_43(const int q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::one_argument_44(const int q) pre(do { struct L { L(int) {} }; (L)1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::one_argument_45(const int q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::one_argument_46(const int q) pre(do { struct L { L(int) {} }; static_cast<L>(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::initialization_47(const int q) pre(do { struct L { L(int) {} }; L l(1); do_return q > 0; }) { return q; }
int C::initialization_48(const int q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; }) { return q; }
int C::initialization_49(const int q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; }) { return q; }
int C::initialization_50(const int q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; }) { return q; }
int C::initialization_51(const int q) pre(do { struct L { L(int) {} }; L l = 1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::initialization_52(const int q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::initialization_53(const int q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::initialization_54(const int q) pre(do { struct L { L(int) {} }; L l{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::initialization_55(const int q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::initialization_56(const int q) pre(do { struct L { L(int) {} }; L l = L(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::two_arguments_57(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L{1, 2}; do_return q > 0; }) { return q; }
int C::two_arguments_58(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L({1, 2}); do_return q > 0; }) { return q; }
int C::two_arguments_59(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L(1, 2); do_return q > 0; }) { return q; }
int C::two_arguments_60(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L({1, 2}); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::two_arguments_61(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L(1, 2); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::two_arguments_62(const int q) pre(do { struct L { L(int, int) {} L(const L &) = default; }; L(1, 2); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::aggregate_braces_63(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{1, 2}; do_return q > 0; }) { return q; }
int C::aggregate_braces_64(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{{1, 2}}; do_return q > 0; }) { return q; }
int C::aggregate_braces_65(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{P{1, 2}}; do_return q > 0; }) { return q; }
int C::aggregate_braces_66(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{{1, 2}}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::aggregate_braces_67(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{P{1, 2}}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::aggregate_braces_68(const int q) pre(do { struct P { int x, y; }; struct L { P p; }; L{P{1, 2}}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::default_argument_69(const int q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1); do_return q > 0; }) { return q; }
int C::default_argument_70(const int q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1, 2); do_return q > 0; }) { return q; }
int C::default_argument_71(const int q) pre(do { struct L { static int g(int a, int b = 2) { return a + b; } }; L::g(1, 2); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_operator_72(const int q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a + b; do_return q > 0; }) { return q; }
int C::member_operator_73(const int q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a.operator+(b); do_return q > 0; }) { return q; }
int C::member_operator_74(const int q) pre(do { struct A { int v; A operator+(A o) const { return {v + o.v}; } }; A a{1}, b{2}; a.operator+(b); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::friend_operator_75(const int q) pre(do { Fr a{1}, b{2}; a + b; do_return q > 0; }) { return q; }
int C::friend_operator_76(const int q) pre(do { Fr a{1}, b{2}; operator+(a, b); do_return q > 0; }) { return q; }
int C::friend_operator_77(const int q) pre(do { Fr a{1}, b{2}; operator+(a, b); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::increment_78(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; ++a; do_return q > 0; }) { return q; }
int C::increment_79(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; }) { return q; }
int C::increment_80(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; }) { return q; }
int C::increment_81(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; }) { return q; }
int C::increment_82(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a++; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::increment_83(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::increment_84(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::increment_85(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::increment_86(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::increment_87(const int q) pre(do { struct A { int v; A &operator++() { ++v; return *this; } int operator++(int) { ++v; return 0; } }; A a{1}; a.operator++(0); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::same_argument_88(const int q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; A(1); do_return q > 0; }) { return q; }
int C::same_argument_89(const int q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; B(1); do_return q > 0; }) { return q; }
int C::same_argument_90(const int q) pre(do { struct A { A(int) {} }; struct B { B(int) {} }; B(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::already_that_type_91(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)x; do_return q > 0; }) { return q; }
int C::already_that_type_92(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A(x); do_return q > 0; }) { return q; }
int C::already_that_type_93(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A{x}; do_return q > 0; }) { return q; }
int C::already_that_type_94(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A(x); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::already_that_type_95(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A{x}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::already_that_type_96(const int q) pre(do { struct A { A(int) {} A(const A &) = default; }; A x(1); (void)A{x}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_name_97(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f(); do_return q > 0; }) { return q; }
int C::member_name_98(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.g(); do_return q > 0; }) { return q; }
int C::member_name_99(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f() + 1; do_return q > 0; }) { return q; }
int C::member_name_100(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.g(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_name_101(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f() + 1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_name_102(const int q) pre(do { struct A { int v; int f() { return 1; } int g() { return 2; } }; A a{1}; a.f() + 1; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_overloads_103(const int q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1); do_return q > 0; }) { return q; }
int C::member_overloads_104(const int q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1L); do_return q > 0; }) { return q; }
int C::member_overloads_105(const int q) pre(do { struct A { int v; int f(int) { return 1; } int f(long) { return 2; } }; A a{1}; a.f(1L); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::block_function_106(const int q) pre(do {  G l(); do_return q > 0; }) { return q; }
int C::block_function_107(const int q) pre(do {  G2 l2(); do_return q > 0; }) { return q; }
int C::block_function_108(const int q) pre(do {  G m(); do_return q > 0; }) { return q; }
int C::block_function_109(const int q) pre(do {  G l(int); do_return q > 0; }) { return q; }
int C::block_function_110(const int q) pre(do {  G2 l2(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::block_function_111(const int q) pre(do {  G m(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::block_function_112(const int q) pre(do {  G l(int); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::block_function_113(const int q) pre(do {  G m(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::block_function_114(const int q) pre(do {  G l(int); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::block_function_115(const int q) pre(do {  G l(int); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::local_method_parameter_116(const int q) pre(do {  struct L { static int g(int a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }
int C::local_method_parameter_117(const int q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; }) { return q; }
int C::local_method_parameter_118(const int q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; }) { return q; }
int C::local_method_parameter_119(const int q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }
int C::local_method_parameter_120(const int q) pre(do {  struct L { static int g(int b) { return b; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::local_method_parameter_121(const int q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::local_method_parameter_122(const int q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::local_method_parameter_123(const int q) pre(do {  struct L { static int g(int a) { return a + 1; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::local_method_parameter_124(const int q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::local_method_parameter_125(const int q) pre(do {  struct L { static int g(long a) { return a; } }; L::g(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_field_126(const int q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.a; do_return q > 0; }) { return q; }
int C::member_field_127(const int q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.b; do_return q > 0; }) { return q; }
int C::member_field_128(const int q) pre(do { struct L { int a = 1; int b = 2; }; L l; (void)l.b; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_function_name_129(const int q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::g(1); do_return q > 0; }) { return q; }
int C::member_function_name_130(const int q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::h(1); do_return q > 0; }) { return q; }
int C::member_function_name_131(const int q) pre(do { struct L { static int g(int a) { return a; } static int h(int a) { return a + 1; } }; L::h(1); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_132(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).v; do_return q > 0; }) { return q; }
int C::member_access_133(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; }) { return q; }
int C::member_access_134(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; }) { return q; }
int C::member_access_135(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; }) { return q; }
int C::member_access_136(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }
int C::member_access_137(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(a + b).w; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_138(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_139(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_140(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_141(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_142(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_143(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_144(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)a.f(); do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_145(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::member_access_146(const int q) pre(do { struct A { int v; int w; A operator+(A o) const { return {v + o.v, w}; } int f() const { return v; } }; A a{1, 2}, b{2, 3}; (void)(&a)->v; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::copy_list_147(const int q) pre(do { struct L { int a; }; L l{}; do_return q > 0; }) { return q; }
int C::copy_list_148(const int q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; }) { return q; }
int C::copy_list_149(const int q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; }) { return q; }
int C::copy_list_150(const int q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; }) { return q; }
int C::copy_list_151(const int q) pre(do { struct L { int a; }; L l = {}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::copy_list_152(const int q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::copy_list_153(const int q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::copy_list_154(const int q) pre(do { struct L { int a; }; L l{1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::copy_list_155(const int q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::copy_list_156(const int q) pre(do { struct L { int a; }; L l = {1}; do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::different_classes_157(const int q) pre(do { struct L { int b; }; L l{1};  do_return q > 0; }) { return q; }  // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int C::different_classes_158(const int q) pre(do { struct L { int a; }; L l{1};  do_return q > 0; }) { return q; }
