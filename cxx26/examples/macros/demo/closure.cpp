// closure!: Rust-style closures, `|x| x > 1`, as C++ lambdas.
#include <algorithm>
#include <cstdio>
#include <memory>
#include <ranges>
#include <string>
#include <vector>

#include "closure.h"

// A lambda cannot capture by default here (namespace scope), so a closure
// written here has no captures: the macro asks where it is invoked.
constexpr auto positive = closure!(|x| x > 0);
static_assert(positive(1) && !positive(0));

// The body of a consteval block is a block scope, also at namespace scope, so
// a closure captures by reference there.
consteval {
  int base = 2;
  auto add_base = closure!(|x| x + base);
  if (add_base(1) != 3)
    throw 0;
}

// So does a default member initializer, which can name the other members.
struct counter_state {
  int step = 3;
  int next = closure!(|x| x + step)(1);
};
static_assert(counter_state{}.next == 4);

int main() {
  // The expression is the returned value; the parameter is `auto&&`.
  auto gt1 = closure!(|x| x > 1);

  // Captures are by reference, as in Rust.
  int k = 10;
  auto add = closure!(|a, b| a + b + k);
  k = 20;

  // `move` copies the captures and the closure may change its copy.
  int n = 100;
  auto counter = closure!(move |x| { n += x; return n; });

  // An explicit capture list moves for real.
  auto p = std::make_unique<int>(5);
  auto deref = closure!([q = std::move(p)] |x| *q + x);

  // Typed parameters in Rust's order, a return type, `_`.
  auto area = closure!(|w: int, h: int| -> long { return long(w) * h; });
  auto seven = closure!(|_| 7);

  std::vector<int> v{3, 1, 2, 5, 4};
  std::ranges::sort(v, closure!(|a, b| a > b));
  auto big = std::ranges::count_if(v, closure!(|x| x > 2));
  auto doubled = v | std::views::transform(closure!(|x| x * 2)) | std::ranges::to<std::vector>();

  // Closures nest.
  auto adder = closure!(|x| closure!(|y| x + y));

  // `counter` keeps its own copy of n, so each result is taken once.
  const int c1 = counter(1);
  const int c2 = counter(1);
  const long areas = area(6, 7);
  const int d = deref(1);
  const int a = adder(3)(4);

  std::printf("gt1(2)=%d gt1(1)=%d add=%d counter=%d,%d n=%d deref=%d area=%ld seven=%d\n", gt1(2), gt1(1),
              add(1, 2), c1, c2, n, d, areas, seven("ignored"));
  std::printf("sorted front=%d big=%ld doubled front=%d adder=%d\n", v.front(), static_cast<long>(big),
              doubled.front(), a);

  const bool ok = positive(3) && !positive(-3) && gt1(2) && !gt1(1) && add(1, 2) == 23 && c1 == 101 && c2 == 102 && n == 100 && d == 6 &&
                  p == nullptr && areas == 42 && seven("x") == 7 && v.front() == 5 && big == 3 &&
                  doubled.front() == 10 && a == 7;
  return ok ? 0 : 1;
}
