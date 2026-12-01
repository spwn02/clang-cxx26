// P0085R4: 0o octal literals. PROVISIONAL: __cpp_0o_octals has no value in the paper.
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=cxx26 -DCXX26 %s -pedantic

#ifndef CXX26
#if __cpp_0o_octals != 202611L
#error "__cpp_0o_octals"
#endif
#else
#ifdef __cpp_0o_octals
#error "C++29 only"
#endif
#endif

static_assert(0o17 == 15);
static_assert(0O7'7 == 63);
static_assert(0o0 == 0);
#ifdef CXX26
// cxx26-warning@-4 {{octal integer literals are a Clang extension}}
// cxx26-warning@-4 {{octal integer literals are a Clang extension}}
// cxx26-warning@-4 {{octal integer literals are a Clang extension}}
#endif

#ifndef CXX26
static_assert(017 == 15);   // expected-warning {{octal literals without a '0o' prefix are deprecated}}
static_assert(0 == 0);      // a lone zero is not deprecated
static_assert(09.5 > 9);    // a floating literal is not an octal literal
static_assert(0x1F == 31 && 0b11 == 3);
#if 010 == 8                // expected-warning {{octal literals without a '0o' prefix are deprecated}}
#endif
#endif

unsigned long long operator""_o(unsigned long long v) { return v; }
auto udl = 0o17_o;
#ifdef CXX26
// cxx26-warning@-2 {{octal integer literals are a Clang extension}}
#endif
