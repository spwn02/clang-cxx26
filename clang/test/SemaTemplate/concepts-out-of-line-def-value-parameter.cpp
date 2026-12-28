// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// The definition of a member template of a class template specialization, when
// its constraint names a parameter of the member template that is not a type:
// the parameters have another depth in the class template, and the constraints
// were told to be different ones.

template <int... I> concept C = true;
template <int... I> constexpr int value = 0;

template <class T> struct X {
  template <int I> requires C<I> static int one();
  template <int I, int J> requires (I + J > 2) static int two();
  template <T V> requires C<V> static int depends();
  template <template <class> class TT> requires (sizeof(TT<int>) > 0)
  static int templ();
  template <int... I> requires C<I...> static int pack();
  template <int... I> requires ((I > 0) && ...) static int fold();
  template <int... I> requires (sizeof...(I) > 1) static int size();
  template <int... I> requires (value<I...[0]> == 0) static int indexed();
  template <int I> requires C<I>
  static int trailing(char (*)[I]) requires (sizeof(T) == 4 && I > 1);
  template <class U> struct Y {
    template <int I> requires C<I> static int nested();
  };

  template <int I, int J> requires C<I> static int other_parameter();
  template <int I> requires (I > 1) static int other_value();
  template <int... I> requires (I...[0] > 1) static int other_index(); // #index
};

template <> template <int I> requires C<I> int X<int>::one() { return 1; }
template <> template <int A, int B> requires (A + B > 2) int X<int>::two() { return 2; }
template <> template <int V> requires C<V> int X<int>::depends() { return 3; }
template <> template <template <class> class TT> requires (sizeof(TT<int>) > 0)
int X<int>::templ() { return 4; }
template <> template <int... I> requires C<I...> int X<int>::pack() { return 5; }
template <> template <int... I> requires ((I > 0) && ...) int X<int>::fold() { return 6; }
template <> template <int... I> requires (sizeof...(I) > 1) int X<int>::size() { return 7; }
template <> template <int... I> requires (value<I...[0]> == 0) int X<int>::indexed() { return 8; }
template <> template <int I> requires C<I>
int X<int>::trailing(char (*)[I]) requires (sizeof(int) == 4 && I > 1) { return 9; }
template <> template <> template <int I> requires C<I>
int X<int>::Y<char>::nested() { return 10; }

template <> template <int I, int J> requires C<J>
int X<int>::other_parameter() { return 0; } // expected-error {{out-of-line definition of 'other_parameter' does not match any declaration}}
template <> template <int I> requires (I > 2)
int X<int>::other_value() { return 0; } // expected-error {{out-of-line definition of 'other_value' does not match any declaration}}
template <> template <int... I> requires (I...[1] > 1)
int X<int>::other_index() { return 0; } // expected-error {{out-of-line definition of 'other_index' does not match any declaration}}
// expected-note@11 3 {{X defined here}}

int use() {
  char array[3];
  return X<int>::one<1>() + X<int>::two<1, 2>() + X<int>::depends<1>() +
         X<int>::pack<1, 2>() + X<int>::fold<1, 2>() + X<int>::size<1, 2>() +
         X<int>::indexed<1>() + X<int>::trailing(&array) +
         X<int>::Y<char>::nested<1>() + X<char>::one<1>();
}
