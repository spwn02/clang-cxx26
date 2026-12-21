// RUN: %clang_cc1 -verify %s -std=c++20

// A library re-exports the names of its inline namespace with
// using-declarations in the enclosing namespace, as the module of the standard
// library does for libc++'s inline ABI namespace. The enclosing namespace then
// finds the entity twice, through the inline namespace and through the shadow
// of the using-declaration, but it is the one entity: the name of the inline
// namespace tells the reader nothing and must not be printed.
namespace lib {
inline namespace __v1 {
struct plain;
template <class T> struct box;
template <class T> void fn(T);
void fn(int);
extern int value;
} // namespace __v1
using __v1::plain;
using __v1::box;
using __v1::fn;
using __v1::value;
} // namespace lib

template <typename> struct R;      // expected-note 4{{template is declared here}}
R<lib::plain> r1;                  // expected-error {{implicit instantiation of undefined template 'R<lib::plain>'}}
R<lib::box<int>> r2;               // expected-error {{implicit instantiation of undefined template 'R<lib::box<int>>'}}
R<lib::box<lib::plain>> r3;        // expected-error {{implicit instantiation of undefined template 'R<lib::box<lib::plain>>'}}

template <int *> struct Q;         // expected-note {{template is declared here}}
Q<&lib::value> q1;                 // expected-error {{implicit instantiation of undefined template 'Q<&lib::value>'}}

template <void (*)(int)> struct P; // expected-note {{template is declared here}}
P<&lib::fn> p1;                    // expected-error {{implicit instantiation of undefined template 'P<&lib::fn>'}}

// An inline namespace that makes the name unambiguous still has to be printed:
// the enclosing namespace finds a different entity too.
namespace other {
inline namespace __v1 {
struct s;
} // namespace __v1
namespace detail {
struct s;
} // namespace detail
using detail::s;
} // namespace other
R<other::__v1::s> r4;              // expected-error {{implicit instantiation of undefined template 'R<other::__v1::s>'}}
