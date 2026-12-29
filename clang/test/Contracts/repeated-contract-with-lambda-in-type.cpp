// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note %s

// A redeclaration that has a function-contract-specifier-seq has the same one
// as the first declaration ([dcl.contract.func]p3, [basic.def.odr]p14: a lambda
// at the same place is the same one). A lambda in a type or in a template
// argument is part of the predicate, body and all, and a class that is a member
// of a specialization for its closure type is told by the specialization.

template <class F> constexpr bool Call = F{}();
template <auto V> constexpr bool callValue() { return V(); }
template <class F> struct Member {
  static constexpr bool value = F{}();
  static constexpr bool get() { return F{}(); }
};
template <class F> bool callType() { return F{}(); }
template <class F> struct Range {
  F f;
  struct Iterator {
    int i;
    int operator*() const { return i; }
    Iterator &operator++() {
      ++i;
      return *this;
    }
    bool operator!=(Iterator other) const { return i != other.i; }
  };
  Iterator begin() const { return {0}; }
  Iterator end() const { return {3}; }
};
template <class F> struct Class {
  F f;
  friend bool test(const Class &c) { return c.f(); }
};
template <class F = decltype([] { return true; })> bool byDefault(F f = {}) {
  return f();
}
auto global = [] { return true; };
auto otherGlobal = [] { return true; };

int nestedClass(const int q) pre([] {
  for (int x : Range{[] { return 1; }})
    return true;
  return false;
}());
int nestedClass(const int q) pre([] {
  for (int x : Range{[] { return 1; }})
    return true;
  return false;
}());

int functionPointer(const int q) pre([] {
  struct S {
    int v;
  };
  bool (*p)(S &);
  p = [](S &s) { return s.v > 0; };
  return true;
}());
int functionPointer(const int q) pre([] {
  struct S {
    int v;
  };
  bool (*p)(S &);
  p = [](S &s) { return s.v > 0; };
  return true;
}());

int friendOfClass(const int q) pre(test(Class{[&] { return q > 0; }}));
int friendOfClass(const int q) pre(test(Class{[&] { return q > 0; }}));

int defaultArgument(const int q) pre(byDefault());
int defaultArgument(const int q) pre(byDefault());

int value(const int q) pre(callValue<[] { return true; }>());
int value(const int q) pre(callValue<[] { return true; }>());
template <class T> int valueT(const T q) pre(callValue<[] { return true; }>());
template <class T> int valueT(const T q) pre(callValue<[] { return true; }>());
int otherValue(const int q) pre(callValue<[] { return true; }>());
int otherValue(const int q) pre(callValue<[] { return false; }>()); // expected-error {{function redeclaration differs in contract specifier sequence}}

int type(const int q) pre(Call<decltype([] { return true; })>);
int type(const int q) pre(Call<decltype([] { return true; })>);
int otherType(const int q) pre(Call<decltype([] { return true; })>);
int otherType(const int q) pre(Call<decltype([] { return false; })>); // expected-error {{function redeclaration differs in contract specifier sequence}}

int written(const int q) pre(decltype([] { return true; }){}());
int written(const int q) pre(decltype([] { return true; }){}());
int otherWritten(const int q) pre(decltype([] { return true; }){}());
int otherWritten(const int q) pre(decltype([] { return false; }){}()); // expected-error {{function redeclaration differs in contract specifier sequence}}

int member(const int q) pre(Member<decltype([] { return true; })>::value);
int member(const int q) pre(Member<decltype([] { return true; })>::value);
int otherMember(const int q) pre(Member<decltype([] { return true; })>::value);
int otherMember(const int q) pre(Member<decltype([] { return false; })>::value); // expected-error {{function redeclaration differs in contract specifier sequence}}
int otherFunction(const int q) pre(Member<decltype([] { return true; })>::get());
int otherFunction(const int q) pre(Member<decltype([] { return false; })>::get()); // expected-error {{function redeclaration differs in contract specifier sequence}}

int specialization(const int q) pre(callType<decltype([] { return true; })>());
int specialization(const int q) pre(callType<decltype([] { return true; })>());
int otherSpecialization(const int q) pre(callType<decltype([] { return true; })>());
int otherSpecialization(const int q) pre(callType<decltype([] { return false; })>()); // expected-error {{function redeclaration differs in contract specifier sequence}}

template <class T> int dependent(const T q) pre(Call<decltype([] { return sizeof(T) > 0; })>);
template <class T> int dependent(const T q) pre(Call<decltype([] { return sizeof(T) > 0; })>);
template <class T> int otherDependent(const T q) pre(Call<decltype([] { return sizeof(T) > 0; })>);
template <class T> int otherDependent(const T q) pre(Call<decltype([] { return sizeof(T) > 1; })>); // expected-error {{function redeclaration differs in contract specifier sequence}}

int variable(const int q) pre([] {
  decltype([] { return 1; }) x;
  return x() > 0;
}());
int variable(const int q) pre([] {
  decltype([] { return 1; }) x;
  return x() > 0;
}());
int otherVariable(const int q) pre([] {
  decltype([] { return 1; }) x;
  return x() > 0;
}());
int otherVariable(const int q) pre([] { // expected-error {{function redeclaration differs in contract specifier sequence}}
  decltype([] { return 2; }) x;
  return x() > 0;
}());

// A lambda that is not in the predicate is one entity.
int closure(const int q) pre(Call<decltype(global)>);
int closure(const int q) pre(Call<decltype(global)>);
int otherClosure(const int q) pre(Call<decltype(global)>);
int otherClosure(const int q) pre(Call<decltype(otherGlobal)>); // expected-error {{function redeclaration differs in contract specifier sequence}}

// The friend that the instantiation of a class declares has the specifier that
// its template has.
template <class T> struct Declares {
  friend int declared(const int q) pre(test(Class{[&] { return q > 0; }}));
};
Declares<int> declares;
int declared(const int q) pre(test(Class{[&] { return q > 0; }})) { return q; }
