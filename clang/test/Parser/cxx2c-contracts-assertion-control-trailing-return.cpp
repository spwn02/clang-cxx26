// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=enforce -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fcontract-evaluation-semantic=enforce -fsyntax-only -verify %s

// The assertion-control form of a function contract specifier (P4451R2),
// `pre<std::contracts::controls::enforced>(...)`, must be recognized after a
// trailing return type exactly as it is after an ordinary declarator. In the
// abstract declarator of the type-id, `pre<...>` used to be annotated as a
// template-id (C++20 [temp.names]p3: an undeclared name followed by '<'), which
// ended the declarator before the keyword (issue #600).

namespace std::contracts::controls {
inline namespace __p4451 {
struct __enforced_t {};
inline constexpr __enforced_t enforced{};
}
}

namespace controls = std::contracts::controls;
using std::contracts::controls::enforced;

template <class T> struct Box { T value; };
struct Holder { int member; };

// Free functions: every contract keyword and every shape of the return type.
auto free_pre(int x) -> int pre<std::contracts::controls::enforced>(x > 0) { return x; }
auto free_post(int x) -> int post<std::contracts::controls::enforced>(r : r > 0) { return x; }
auto free_both(int x) -> int pre<controls::enforced>(x > 0) post<controls::enforced>(r : r > 0) { return x; }
auto free_plain_then_control(int x) -> int pre(x > 0) post<enforced>(r : r > 0) { return x; }
auto free_control_then_plain(int x) -> int pre<enforced>(x > 0) post(r : r > 0) { return x; }
auto free_spaces(int x) -> int pre< controls::enforced >(x > 0) { return x; }
auto free_attribute(int x) -> int pre<enforced> [[]] (x > 0) { return x; }
auto free_reserved_spelling(int x) -> int __pre<enforced>(x > 0) __post<enforced>(r : r > 0) { return x; }
auto free_declaration(int x) -> int pre<enforced>(x > 0);
auto free_pointer(int x) -> int * pre<enforced>(x > 0) { return nullptr; }
auto free_reference(int x) -> const int & pre<enforced>(x > 0) { static int i; return i; }
auto free_array_reference(int x) -> int (&)[2] pre<enforced>(x > 0) { static int a[2]; return a; }
auto free_function_pointer(int x) -> int (*)(int) pre<enforced>(x > 0) { return nullptr; }
auto free_member_pointer(int x) -> int Holder::* pre<enforced>(x > 0) { return nullptr; }
auto free_member_function_pointer(int x) -> int (Holder::*)(int) pre<enforced>(x > 0);
auto free_specialization(int x) -> Box<int> pre<enforced>(x > 0) { return {x}; }
auto free_nested_specialization(int x) -> Box<Box<int>> pre<enforced>(x > 0) { return {{x}}; }
auto free_decltype(int x) -> decltype(x) pre<enforced>(x > 0) { return x; }
auto free_decltype_auto(int x) -> decltype(auto) pre<enforced>(x > 0) { return x; }
auto free_noexcept(int x) noexcept -> int pre<enforced>(x > 0) { return x; }
auto free_void(int x) -> void pre<enforced>(x > 0) {}

// A requires-clause comes before the contract specifiers.
template <class T> concept Any = true;
template <class T> auto free_requires(T x) -> T requires Any<T> pre<enforced>(true) { return x; }

template <class T> auto function_template(T x) -> T pre<enforced>(x > 0) post<enforced>(r : r > 0) { return x; }
template <class T> auto dependent_return(T x) -> typename T::type pre<enforced>(true) { return x; }
template <class T> auto nested_template_return(T x) -> Box<Box<T>> pre<enforced>(true) { return {{x}}; }

// Block-scope declarations.
void block_scope() {
  auto f(int x) -> int pre<enforced>(x > 0);
  auto g(int x) -> int post<enforced>(r : r > 0);
}

// Member functions, whose contracts are late parsed.
struct Members {
  bool ok = true;
  int value = 1;
  auto pre_only() const -> int pre<enforced>(ok) { return value; }
  auto post_only() const -> int post<enforced>(r : r > 0) { return value; }
  auto both() const -> int pre<enforced>(ok) post<enforced>(r : r > 0) { return value; }
  auto plain_then_control() const -> int pre(ok) post<enforced>(r : r > 0) { return value; }
  auto control_then_plain() const -> int pre<enforced>(ok) post(r : r > 0) { return value; }
  auto attribute() const -> int pre<enforced> [[]] (ok) { return value; }
  auto qualified() const & noexcept -> int pre<enforced>(ok) { return value; }
  auto pointer() const -> int * pre<enforced>(ok) { return nullptr; }
  auto specialization() const -> Box<int> pre<enforced>(ok) { return {value}; }
  static auto static_member(int x) -> int pre<enforced>(x > 0) { return x; }
  auto declared() const -> int pre<enforced>(ok);
  auto defined_later(int x) const -> int pre<enforced>(x > 0);
  template <class T> auto member_template(T x) const -> T pre<enforced>(ok) { return x; }
};
auto Members::declared() const -> int pre<enforced>(ok) { return value; }
auto Members::defined_later(int x) const -> int pre<enforced>(x > 0) { return x; }

template <class T> struct Template {
  T value{};
  bool ok = true;
  auto get() const -> T pre<enforced>(ok) { return value; }
  auto result() const -> T post<enforced>(r : ok) { return value; }
  auto wrapped() const -> Box<T> pre<enforced>(ok) { return {value}; }
  auto out_of_line() const -> T pre<enforced>(ok);
  template <class U> auto member_template(U u) const -> U pre<enforced>(ok) { return u; }
};
template <class T> auto Template<T>::out_of_line() const -> T pre<enforced>(ok) { return value; }

// Lambdas.
void lambdas() {
  auto a = []() -> int pre<enforced>(true) { return 1; };
  auto b = [](int x) mutable -> int pre<enforced>(x > 0) post<enforced>(r : r > 0) { return x; };
  auto c = [](int x) -> int pre(x > 0) post<enforced>(r : r > 0) { return x; };
  auto d = [](int x) constexpr -> int pre<enforced>(x > 0) { return x; };
  auto e = []<class T>(T x) -> T pre<enforced>(true) { return x; };
  auto f = [](auto x) -> auto pre<enforced>(true) { return x; };
}

// contract_assert<...> in the bodies of such functions.
auto assertion_in_body(int x) -> int pre<enforced>(x > 0) {
  contract_assert<enforced>(x > 0);
  auto l = [](int y) -> int pre<enforced>(y > 0) { contract_assert<enforced>(y > 0); return y; };
  return l(x);
}

// `pre` and `post` still name an ordinary function, variable or class template
// when no contract specifier is meant.
namespace ordinary_names {
template <class T> struct pre { int member; };
auto member_pointer(int x) -> int pre<int>::*;
auto member_pointer_then_contract(int x) -> int pre<int>::* pre<enforced>(x > 0) { return nullptr; }
template <class T> void post(T);
auto after_function(int x) -> int post<enforced>(r : r > 0) { return x; }
}

// A control that is not std::contracts::controls::enforced is diagnosed once,
// without a cascade into the rest of the declaration.
template <class T> struct Wrong {};
auto bad_control(int x) -> int pre<Wrong<int>>(x > 0) { return x; } // expected-error {{assertion-control id-expression must denote std::contracts::controls::enforced}}
auto bad_nested_control(int x) -> int post<Wrong<Wrong<int>>>(r : r > 0) { return x; } // expected-error {{assertion-control id-expression must denote std::contracts::controls::enforced}}
struct BadMembers {
  auto bad_control(int x) -> int pre<Wrong<int>>(x > 0) { return x; } // expected-error {{assertion-control id-expression must denote std::contracts::controls::enforced}}
  auto bad_nested_control(int x) -> int post<Wrong<Wrong<int>>>(r : r > 0) { return x; } // expected-error {{assertion-control id-expression must denote std::contracts::controls::enforced}}
  auto after_error(int x) -> int pre<enforced>(x > 0) { return x; }
};
