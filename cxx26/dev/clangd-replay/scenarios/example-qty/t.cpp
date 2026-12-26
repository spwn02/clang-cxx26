#include <qty.h>

constexpr auto trip = qty!(3 km + 200 m);
constexpr auto accel = qty!(9.81 m/s^2);
constexpr auto pending = qty!(3  );
constexpr auto prefix = qty!(3 k + 1 m);
constexpr auto closing = qty!(3 );
constexpr auto mixed = qty!(3 km + 2 s);
#define ID(x) (x)
constexpr auto wrapped = ID(qty!(3 km));
constexpr auto mixed2 = qty!(3 km + 2 kmm);
