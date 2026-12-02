// P3861 (R0 design; adopted R1 not yet published): library-designated structural types.
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify=expected,cxx29 %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=cxx26,expected -DCXX26 %s

template <class T> class [[clang::structural_type]] view {
  const T *data_;
  unsigned long size_;

public:
  constexpr view(const T *d, unsigned long n) : data_(d), size_(n) {}
};

// Not designated: private members make it non-structural.
template <class T> class plain {
  const T *data_;
public:
  constexpr plain(const T *d) : data_(d) {}
};

// Designated, but a mutable member is still not structural.
class [[clang::structural_type]] mut {
  mutable int m;
public:
  constexpr mut() : m(0) {}
};

// Designated, but a member of a non-structural type is not structural either.
class [[clang::structural_type]] holder {
  plain<char> p;
public:
  constexpr holder() : p(nullptr) {}
};

static constexpr char text[] = "abc";
static constexpr char other[] = "abc";

template <view<char> V> struct S {};
template <plain<char> P> struct Q {};
template <mut M> struct R {};
template <holder H> struct H2 {};

#ifdef CXX26
// cxx26-error@37 {{type 'view<char>' of non-type template parameter is not a structural type}}
// cxx26-note@6 {{'view<char>' is not a structural type because it has a non-static data member that is not public}}
#else
// Equivalence is member-wise: the same pointer and size name the same type,
// a different object (even with equal contents) or size does not.
static_assert(__is_same(S<view<char>(text, 3)>, S<view<char>(text, 3)>));
static_assert(!__is_same(S<view<char>(text, 3)>, S<view<char>(other, 3)>));
static_assert(!__is_same(S<view<char>(text, 2)>, S<view<char>(text, 3)>));
#endif

// Not designated, non-public member.
// expected-error@38 {{type 'plain<char>' of non-type template parameter is not a structural type}}
// expected-note@15 {{'plain<char>' is not a structural type because it has a non-static data member that is not public}}
// Designated, but a mutable member.
// expected-error@39 {{type 'mut' of non-type template parameter is not a structural type}}
// cxx29-note@22 {{'mut' is not a structural type because it has a mutable non-static data member}}
// cxx26-note@22 {{'mut' is not a structural type because it has a non-static data member that is not public}}
// Designated, but a member of a non-structural type.
// expected-error@40 {{type 'holder' of non-type template parameter is not a structural type}}
// cxx29-note@29 {{'holder' is not a structural type because it has a non-static data member of non-structural type 'plain<char>'}}
// cxx29-note@15 {{'plain<char>' is not a structural type because it has a non-static data member that is not public}}
// cxx26-note@29 {{'holder' is not a structural type because it has a non-static data member that is not public}}
