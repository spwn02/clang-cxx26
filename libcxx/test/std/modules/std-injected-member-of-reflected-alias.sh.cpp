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

// The type of an injected member is a reflected alias. The class is written to a
// module, which gets <meta> from its global module fragment or from the module std.

// RUN: rm -rf %t && mkdir %t
// RUN: %{cxx} %{compile_flags} -Wno-reserved-module-identifier -Wno-reserved-user-defined-literal \
// RUN:     --precompile -o %t/std.pcm -c %{module-dir}/std.cppm
// RUN: %{cxx} %{compile_flags} --precompile -o %t/header.pcm %S/Inputs/injected-member-header.cppm
// RUN: %{cxx} %{compile_flags} -fmodule-file=std=%t/std.pcm --precompile -o %t/imported.pcm %S/Inputs/injected-member-import.cppm
// RUN: %{cxx} %{compile_flags} -fmodule-file=std=%t/std.pcm -fmodule-file=header=%t/header.pcm \
// RUN:     -fmodule-file=imported=%t/imported.pcm -fsyntax-only %s

import std;
import header;
import imported;
static_assert(Record{42}.width == 42);
static_assert(std::same_as<decltype(Record::width), int>);
static_assert(std::meta::dealias(std::meta::type_of(^^Record::width)) == ^^int);
static_assert(integers.width == 1 && integers.height == 2);
static_assert(Size<std::string>{"a", "b"}.height == "b");
static_assert(std::same_as<decltype(Size<std::string>::height), std::string>);
