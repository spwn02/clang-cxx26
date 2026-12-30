//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23, c++26
// UNSUPPORTED: clang-modules-build
// UNSUPPORTED: gcc

// XFAIL: has-no-cxx-module-support

// The static data members that are injected into a class template of a module are
// defined where they are used, once in the program, as those that are written.

// RUN: rm -rf %t && mkdir %t
// RUN: %{cxx} %{compile_flags} --precompile -o %t/defs.pcm %S/Inputs/injected-static-member.cppm
// RUN: %{cxx} %{compile_flags} -c -o %t/defs.o %t/defs.pcm
// RUN: %{cxx} %{compile_flags} -O0 -g -fmodule-file=defs=%t/defs.pcm -c -o %t/main0.o %s
// RUN: %{cxx} %{compile_flags} -O0 -g -fmodule-file=defs=%t/defs.pcm -c -o %t/other0.o %S/Inputs/injected-static-member-other.cpp
// RUN: %{cxx} %{compile_flags} -O2 -fmodule-file=defs=%t/defs.pcm -c -o %t/main2.o %s
// RUN: %{cxx} %{compile_flags} -O2 -fmodule-file=defs=%t/defs.pcm -c -o %t/other2.o %S/Inputs/injected-static-member-other.cpp
// RUN: %{cxx} %t/main0.o %t/other0.o %t/defs.o %{flags} %{link_flags} -o %t/t0.exe
// RUN: %{exec} %t/t0.exe
// RUN: %{cxx} %t/main2.o %t/other2.o %t/defs.o %{flags} %{link_flags} -o %t/t2.exe
// RUN: %{exec} %t/t2.exe
// RUN: %{cxx} %t/main0.o %t/other2.o %t/defs.o %{flags} %{link_flags} -o %t/t02.exe
// RUN: %{exec} %t/t02.exe

#include <cassert>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
import defs;

const int* otherValue();
const std::string_view* otherLayout();
int* otherVariable();
const int* otherDirect();
const int* otherNotTemplate();
const int* otherArray();
const std::optional<int>* otherOptional();
std::string* otherString();
std::string* otherThreadLocal();

template <class T>
const T& atRunTime(const T& value) {
  const T* volatile pointer = &value;
  return *pointer;
}

static_assert(Injected<void*>::value == 42);

int main(int, char**) {
  // One object in the program.
  assert(otherValue() == &Injected<char>::value && *otherValue() == 42);
  assert(otherLayout() == &Injected<char>::layout && *otherLayout() == "payload niche");
  assert(otherVariable() == &Injected<char>::variable && *otherVariable() == 1);
  assert(otherDirect() == &Direct<char>::value && *otherDirect() == 42);
  assert(otherNotTemplate() == &NotTemplate::value && *otherNotTemplate() == 42);
  Injected<char>::variable = 5;
  assert(*otherVariable() == 5);

  assert(otherArray() == Injected<char>::array && otherArray()[0] == 1 && otherArray()[99] == 0);
  assert(otherOptional() == &Injected<char>::optional && *otherOptional() == 3);
  assert(otherString() == &Injected<char>::string && otherString()->starts_with("a string"));
  assert(otherThreadLocal() == &Injected<char>::threadLocal && *otherThreadLocal() == "thread_local");
  assert(!atRunTime(Injected<char>::optionalEmpty));
  assert(std::get<char>(atRunTime(Injected<char>::variant)) == 'c');
  assert(atRunTime(Injected<char>::union_).large == 5);
  assert(atRunTime(Injected<char>::unions)[0].large == 6 && atRunTime(Injected<char>::unions)[1].small == 'd');
  assert(atRunTime(Injected<char>::bitFields).a == 2 && atRunTime(Injected<char>::bitFields).b == 9);

  // Another one for each specialization.
  assert(&Injected<int>::value != &Injected<char>::value);
  assert(&Injected<int>::variable != &Injected<char>::variable && Injected<int>::variable == sizeof(int));

  // A reference binds to it.
  const std::string_view& layout = Injected<long>::layout;
  assert(&layout == &Injected<long>::layout && layout.size() == 13);
  assert(std::string_view(Injected<long>::text) == "payload niche");
  return 0;
}
