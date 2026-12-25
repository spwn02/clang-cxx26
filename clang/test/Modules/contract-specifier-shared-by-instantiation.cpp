// A member function template with a contract specifier, in a class template
// that the module instantiates, is read back in another translation unit that
// instantiates the class template for a different argument. The specifier of
// the instantiated member is shared with the pattern's, so the specifier's
// declaration context is a different function from the one whose record is
// read first. Loading that context while the specifier is half read used to
// reach ContractSpecifierDecl::setOwningFunction with contracts that were not
// read yet and crash.
//
// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang -std=c++29 -x c++-module --precompile %t/box.cppm -o %t/box.pcm
// RUN: %clang -std=c++29 -fmodule-file=box=%t/box.pcm -fsyntax-only -Xclang -verify %t/use.cpp
// RUN: %clang -std=c++29 -fmodule-file=box=%t/box.pcm -fsyntax-only -Xclang -verify -DMEMBER %t/use.cpp
// RUN: %clang -std=c++29 -fmodule-file=box=%t/box.pcm -fsyntax-only -Xclang -verify -DRESULT %t/use.cpp
// RUN: %clang -std=c++29 -fmodule-file=box=%t/box.pcm -fsyntax-only -Xclang -verify -DHOLDER %t/use.cpp
// RUN: %clang -std=c++29 -fmodule-file=box=%t/box.pcm -fsyntax-only -Xclang -code-completion-at=%t/complete.cpp:2:69 %t/complete.cpp | FileCheck %s

//--- box.cppm
export module box;

export template <class T> class Box {
public:
  constexpr auto unwrap(this auto &&self) noexcept -> decltype(auto)
      pre(self.ok_) {
    return (self.v_);
  }
  constexpr auto get() noexcept -> T &pre(ok_) { return v_; }
  constexpr auto sum(const int n) noexcept -> int
      pre(n >= 0) post(r : r >= n) {
    return n + 1;
  }
  constexpr bool has() const noexcept { return ok_; }

  T v_{};
  bool ok_{};
};

// The module instantiates the class template, so the instantiated members and
// the pattern's members are all written, and the specifier is shared between
// a pattern function and its instantiation.
static_assert(sizeof(Box<int>) > 0);
static_assert(Box<int>{}.has() == false);

//--- use.cpp
// expected-no-diagnostics
import box;

#if defined(MEMBER)
// Reading the members of a second specialization.
static_assert(sizeof(Box<unsigned>) > 0);
static_assert(!Box<unsigned>{}.has());
constexpr int member_use() {
  Box<unsigned> b;
  b.ok_ = true;
  return static_cast<int>(b.get() + 1u);
}
static_assert(member_use() == 1);
#elif defined(RESULT)
// A postcondition with a result name, on a specialization the module did not
// instantiate.
static_assert(Box<long>{}.sum(3) == 4);
#elif defined(HOLDER)
// A class template that holds a Box member, instantiated here.
template <class T> struct Holder {
  Box<T> b_;
  constexpr bool has() const { return b_.has(); }
};
static_assert(!Holder<char>{}.has());
#else
static_assert(sizeof(Box<unsigned>) > 0);
static_assert(sizeof(Box<long>) > 0);
#endif

//--- complete.cpp
import box;
template <class T> struct W { Box<T> b_; bool f() const { return b_.has(); } };
// Completion after `b_.` instantiates Box<T> members through the module.
// CHECK-DAG: COMPLETION: has : [#bool#]has()[# const#]
// CHECK-DAG: COMPLETION: unwrap : [#decltype(auto)#]unwrap()
