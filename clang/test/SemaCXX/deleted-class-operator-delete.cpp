// RUN: %clang_cc1 -std=c++17 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-pc-windows-msvc -fsyntax-only -verify %s

// [basic.def.odr]: the definition of a constructor odr-uses the non-placement
// allocation and deallocation functions of its class, the definition of a
// destructor the deallocation function. That does not make a deleted function
// ill-formed: [dcl.fct.def.delete] makes a construct that designates a deleted
// function ill-formed, and a constructor or destructor definition designates no
// allocation or deallocation function. A delete-expression, a new-expression
// and the definition of a virtual destructor ([class.dtor]) do. Giving a class
// a deleted operator delete or operator new, to forbid dynamic allocation, is an
// idiom (llvm::yaml::Node).

using size_t = decltype(sizeof(0));

struct B { void operator delete(void *) = delete; };
struct D : B { D() {} ~D() {} };

struct E { void operator delete(void *) = delete; /* #E_delete */ E() {} ~E() {} };

struct F { static void *operator new(size_t) = delete; /* #F_new */ F() {} };

struct G { void operator delete(void *, size_t) = delete; G() {} ~G() {} };

struct H { void operator delete(void *) = delete; H(); ~H(); };
H::H() {}
H::~H() {}

struct I { void operator delete(void *) = delete; I() = default; };
I i;

template <class T> struct TB { void operator delete(void *) = delete; TB() {} ~TB() {} };
TB<int> tb;

// What stays an error.

// The definition of a virtual destructor selects the deallocation function, which
// is deleted.
struct V { void operator delete(void *) = delete; /* #V_delete */ virtual ~V() {} };
// expected-error@-1 {{attempt to use a deleted function}}
// expected-note@#V_delete {{'operator delete' has been explicitly marked deleted here}}

// A delete-expression, a new-expression and a call name the function.
void use(E *p) {
  delete p;                 // expected-error {{attempt to use a deleted function}}
  new F;                    // expected-error {{call to deleted function 'operator new'}}
  E::operator delete(p);    // expected-error {{attempt to use a deleted function}}
}
// expected-note@#E_delete 2 {{'operator delete' has been explicitly marked deleted here}}
// expected-note@#F_new {{candidate function has been explicitly deleted}}
