// RUN: %clang_cc1 -fsyntax-only -verify -std=c++20 %s

// 'std:P::x' (a single colon) is corrected to 'std::', and then 'P' is found
// by the recovery lookup as the template parameter. A template parameter
// cannot follow a qualifier: this is diagnosed, it must not assert (it did, in
// ASTContext::getTypeDeclType, from clangd while the line was being typed).
namespace std {}
template <class P> // expected-note {{'P' declared here}}
concept Policy = requires { std:P::rules(); };
// expected-error@-1 {{unexpected ':' in nested name specifier; did you mean '::'?}}
// expected-error@-2 {{'P' is not a class, namespace, or enumeration}}
