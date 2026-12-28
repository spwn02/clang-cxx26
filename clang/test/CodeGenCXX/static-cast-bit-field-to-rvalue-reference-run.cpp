// RUN: %clangxx -std=c++11 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++26 -O2 %s -o %t
// RUN: %t

// [expr.static.cast]p3: for a bit-field, the lvalue-to-rvalue conversion is
// applied to the operand of a static_cast to an rvalue reference, and the
// result refers to a temporary. The reference was bound to the bit-field, which
// is an assertion failure, or a reference to its storage unit.

struct Bits {
  unsigned a : 3;
  int b : 5;
  const int c : 6;
  long long d : 40;
};

static int plain(int &&x) { return x; }
static int constant(const int &&x) { return x; }
static int widened(long &&x) { return (int)x; }

template <class T> int in_template(T &t) {
  return static_cast<int &&>(t.b) * 100 + static_cast<const int &&>(t.c);
}

int main() {
  Bits bits = {5, -7, 21, -3};
  if (static_cast<unsigned &&>(bits.a) != 5)
    return 1;
  if (plain(static_cast<int &&>(bits.b)) != -7)
    return 2;
  if (constant(static_cast<const int &&>(bits.c)) != 21)
    return 3;
  if (widened(static_cast<long &&>(bits.b)) != -7)
    return 4;
  if (static_cast<long long &&>(bits.d) != -3)
    return 5;
  if (in_template(bits) != -679)
    return 6;
  // A temporary, and not the bit-field.
  int &&r = static_cast<int &&>(bits.b);
  r = 1;
  if (bits.b != -7)
    return 7;
  return 0;
}
