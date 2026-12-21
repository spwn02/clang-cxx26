// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=enforce -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fcontract-evaluation-semantic=enforce -fsyntax-only -verify %s

// The assertion-control specifier after a trailing return type must not only
// parse (clang/test/Parser/cxx2c-contracts-assertion-control-trailing-return.cpp)
// but be recorded and evaluated: it takes part in redeclaration matching and an
// enforced contract that fails in a constant expression is diagnosed (#600).

namespace std::contracts::controls {
inline namespace __p4451 {
struct __enforced_t {};
inline constexpr __enforced_t enforced{};
}
}

using std::contracts::controls::enforced;

// Free functions.
constexpr auto free_pre(int x) -> int pre<enforced>(x > 0) { return x; }
static_assert(free_pre(1) == 1);
static_assert(free_pre(-1) == -1); // expected-error {{static assertion expression is not an integral constant expression}} \
                                   // expected-note {{in call to 'free_pre(-1)'}}
// expected-error@-4 {{contract failed during execution of constexpr function}}

constexpr auto free_post(int x) -> int post<enforced>(r : r > 0) { return x; }
static_assert(free_post(1) == 1);
static_assert(free_post(-1) == -1); // expected-error {{static assertion expression is not an integral constant expression}} \
                                    // expected-note {{in call to 'free_post(-1)'}}
// expected-error@-4 {{contract failed during execution of constexpr function}}

constexpr auto free_mixed(int x) -> int pre(x > 0) post<enforced>(r : r > 1) { return x; }
static_assert(free_mixed(2) == 2);
static_assert(free_mixed(1) == 1); // expected-error {{static assertion expression is not an integral constant expression}} \
                                   // expected-note {{in call to 'free_mixed(1)'}}
// expected-error@-4 {{contract failed during execution of constexpr function}}

// Member functions of a class template, as in a std::optional-like type.
template <class T> class Option {
public:
  constexpr Option(T v, bool has) : value_(v), has_value_(has) {}
  [[nodiscard]] constexpr auto unwrap() const -> T pre<enforced>(has_value_) { return value_; }
  constexpr auto checked() const -> T pre<enforced>(has_value_) post<enforced>(r : r == value_) { return value_; }

private:
  T value_;
  bool has_value_;
};
static_assert(Option<int>{3, true}.unwrap() == 3);
static_assert(Option<int>{3, true}.checked() == 3);
static_assert(Option<int>{3, false}.unwrap() == 3); // expected-error {{static assertion expression is not an integral constant expression}} \
                                                    // expected-note {{in call to 'Option<int>{3, false}.unwrap()'}}
// expected-error@-11 {{contract failed during execution of constexpr function}}

// Lambdas.
constexpr auto lambda = [](int x) -> int pre<enforced>(x > 0) { return x; };
static_assert(lambda(2) == 2);
static_assert(lambda(0) == 0); // expected-error {{static assertion expression is not an integral constant expression}} \
                               // expected-note {{in call to 'lambda.operator()(0)'}}
// expected-error@-4 {{contract failed during execution of constexpr function}}

// Redeclarations must repeat the assertion-control specifier.
auto changed(int x) -> int pre<enforced>(x > 0); // expected-note {{contract previously specified with a different assertion-control-specifier}}
auto changed(int x) -> int pre(x > 0) { return x; } // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}
auto changed_back(int x) -> int pre(x > 0); // expected-note {{contract previously specified with a different assertion-control-specifier}}
auto changed_back(int x) -> int pre<enforced>(x > 0) { return x; } // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}
auto same(int x) -> int post<enforced>(r : r > 0);
auto same(int x) -> int post<enforced>(r : r > 0) { return x; }

struct Redeclared {
  auto f(int x) const -> int pre<enforced>(x > 0); // expected-note {{contract previously specified with a different assertion-control-specifier}}
  auto g(int x) const -> int pre<enforced>(x > 0);
};
auto Redeclared::f(int x) const -> int pre(x > 0) { return x; } // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}
auto Redeclared::g(int x) const -> int pre<enforced>(x > 0) { return x; }

template <class T> struct RedeclaredTemplate {
  auto f(T x) const -> T pre<enforced>(x > 0); // expected-note {{contract previously specified with a different assertion-control-specifier}}
};
template <class T> auto RedeclaredTemplate<T>::f(T x) const -> T pre(x > 0) { return x; } // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}

// The control still has to name std::contracts::controls::enforced.
namespace wrong {
inline constexpr int enforced = 0;
}
auto wrong_entity(int x) -> int pre<wrong::enforced>(x > 0) { return x; } // expected-error {{assertion-control id-expression must denote std::contracts::controls::enforced}}
template <class T> auto dependent_control(T x) -> T pre<T::label>(true) { return x; } // expected-error {{assertion-control id-expression must not be type- or value-dependent}}
struct WrongMember {
  auto f(int x) const -> int pre<wrong::enforced>(x > 0) { return x; } // expected-error {{assertion-control id-expression must denote std::contracts::controls::enforced}}
};
