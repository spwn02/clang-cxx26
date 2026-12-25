// RUN: %clang_cc1 -std=c++17 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++17 -fsyntax-only -Wno-error=function-type-language-linkage -verify=warn -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -Wno-function-type-language-linkage -verify=none -verify-ignore-unexpected=note %s
// none-no-diagnostics

// A function with C++ language linkage that is noexcept is passed where a
// pointer to a function with C language linkage is expected, and the function
// is selected from an overload set or is a specialization of a function
// template (as the callbacks of InitOnceExecuteOnce in compiler-rt's
// sanitizer_win_immortalize.h). Both the function pointer conversion (noexcept)
// and the language linkage ([dcl.link]p1) change, which is diagnosed with
// -Wfunction-type-language-linkage like the change of the language linkage
// alone, so that it is accepted when the diagnostic is downgraded or disabled.

extern "C" {
void take_c(void (*)(int));
typedef void (*CPtr)(int);
template <class T> void ctne(int) noexcept {} // C language linkage
}
void take_x(void (*)(int));

// An overload set whose selected function is noexcept.
void ov_ne(int) noexcept;
void ov_ne(long);
// Without noexcept, which was accepted before.
void ov_th(int);
void ov_th(long);

// Two function templates of one name, as in sanitizer_win_immortalize.h.
template <class Ty> void tne(int) noexcept {}
template <class Ty, typename Arg> void tne(int) noexcept {}
template <class Ty> void tth(int) {}
template <class Ty, typename Arg> void tth(int) {}

void use() {
  take_c(ov_ne); // expected-error {{changes the language linkage of the function type}} warn-warning {{changes the language linkage of the function type}}
  take_c(&ov_ne); // expected-error {{changes the language linkage of the function type}} warn-warning {{changes the language linkage of the function type}}
  take_c(ov_th); // expected-error {{changes the language linkage of the function type}} warn-warning {{changes the language linkage of the function type}}
  take_c(tne<int>); // expected-error {{changes the language linkage of the function type}} warn-warning {{changes the language linkage of the function type}}
  take_c(&tne<int>); // expected-error {{changes the language linkage of the function type}} warn-warning {{changes the language linkage of the function type}}
  take_c(tth<int>); // expected-error {{changes the language linkage of the function type}} warn-warning {{changes the language linkage of the function type}}
  CPtr p = tne<char>; // expected-error {{changes the language linkage of the function type}} warn-warning {{changes the language linkage of the function type}}
  p = ov_ne; // expected-error {{changes the language linkage of the function type}} warn-warning {{changes the language linkage of the function type}}

  // No difference in the language linkage: no diagnostic.
  take_x(ov_ne);
  take_x(tne<int>);
  take_c(ctne<int>);
  void (*q)(int) = ov_ne;
  (void)q;
  // A cast is how the language linkage is changed.
  take_c(static_cast<CPtr>(tth<int>));
}

// The same inside a template, where the function is selected when it is
// instantiated.
template <class Ty> void in_template() {
  take_c(tne<Ty>); // expected-error {{changes the language linkage of the function type}} warn-warning {{changes the language linkage of the function type}}
}
template void in_template<int>();
