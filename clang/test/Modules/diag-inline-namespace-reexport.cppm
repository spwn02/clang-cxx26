// RUN: rm -rf %t
// RUN: mkdir -p %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++20 -emit-module-interface %t/lib.cppm -o %t/lib.pcm
// RUN: %clang_cc1 -std=c++20 -fmodule-file=lib=%t/lib.pcm %t/use.cpp -verify

// The module of the standard library declares its names with using-declarations
// of the entities of an inline ABI namespace that the library declares in the
// global module fragment. A diagnostic prints them as the user spells them,
// not with the name of the inline namespace.

//--- lib.cppm
module;
namespace lib {
inline namespace __v1 {
template <class T> struct box {
  T value;
};
} // namespace __v1
} // namespace lib
export module lib;
export namespace lib {
using lib::__v1::box;
} // namespace lib

//--- use.cpp
import lib;

template <class T> struct Option {
  Option(int) : value_() {} // expected-error {{reference to type 'const lib::box<int>' requires an initializer}}
  auto as_ref() const -> Option<const T &> {
    return Option<const T &>(0); // expected-note {{in instantiation of member function 'Option<const lib::box<int> &>::Option' requested here}}
  }
  T value_;
};

void f() {
  Option<lib::box<int>> o(0);
  o.as_ref(); // expected-note {{in instantiation of member function 'Option<lib::box<int>>::as_ref' requested here}}
}
