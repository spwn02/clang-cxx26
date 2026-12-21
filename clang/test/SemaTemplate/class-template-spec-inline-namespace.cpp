// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s

// A specialization declared outside the namespace of a template that lives in
// an inline namespace is diagnosed with the namespace the user names, not with
// the inline namespace (the ABI namespace of a standard library, for example).

namespace N {
inline namespace v1 {
template <class T> struct A; // expected-note {{explicitly specialized declaration is here}}
} // namespace v1
} // namespace N

namespace M {
template <class T> struct N::A<T *> {}; // expected-error {{class template partial specialization of 'A' not in a namespace enclosing 'N'}}
}

namespace N2 {
inline namespace v1 {
inline namespace v2 {
template <class T> struct C; // expected-note {{explicitly specialized declaration is here}}
template <class T> struct D {}; // expected-note {{explicitly specialized declaration is here}}
} // namespace v2
} // namespace v1
} // namespace N2

namespace M2 {
template <class T> struct N2::C<T *> {}; // expected-error {{class template partial specialization of 'C' not in a namespace enclosing 'N2'}}
template <> struct N2::D<int> {};        // expected-error {{class template specialization of 'D' not in a namespace enclosing 'N2'}}
}

// An inline namespace directly in the global namespace is the global scope.
inline namespace G {
template <class T> struct B; // expected-note {{explicitly specialized declaration is here}}
} // namespace G

namespace M3 {
template <class T> struct B<T *> {}; // expected-error {{class template partial specialization of 'B' must occur at global scope}}
}

// Declared in the enclosing namespace, or in the inline namespace itself,
// the same specializations are fine.
namespace N {
template <class T> struct A<T **> {};
inline namespace v1 {
template <class T> struct A<T &> {};
} // namespace v1
} // namespace N
