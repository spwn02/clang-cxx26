// RUN: %clangxx -std=c++29 %s -o %t && %t

// A fold expression over a match in a generic lambda that is in a template:
// the match is transformed with the lambda first, and names the pack of the
// transformed lambda when the lambda is called.

template <class T> int declares(T U) {
  return [](auto... X) {
    return (0 + ... + match (X) -> int { case int Y => Y; });
  }(U, U + 1);
}
template <class T> int handlerNames(T U) {
  return [](auto... X) {
    return (0 + ... + match (1) -> int { case _ => X; });
  }(U, U + 1);
}
template <int N> struct Constant { static constexpr int Value = N; };
template <class T> int patternNames(T) {
  return []<class... X>(X...) {
    return (0 + ... + match (1) -> int { case X::Value => 1; case _ => 2; });
  }(Constant<1>(), Constant<2>());
}
template <class T> int guardNames(T U) {
  return [](auto... X) {
    return (0 + ... + match (1) -> int { case _ if (X > 1) => 1; case _ => X; });
  }(U, U + 1);
}
template <class T> int inLambda(T U) {
  return []<class... X>(X... Xs) {
    return (0 + ... + [&] {
      return match (Xs) -> int { case X Y => Y; };
    }());
  }(U, U + 1);
}
int inGenericLambda() {
  return [](auto U) {
    return [](auto... X) {
      return (0 + ... + match (X) -> int { case int Y => Y; });
    }(U, U + 1);
  }(1);
}

int main() {
  return !(declares(1) == 3 && handlerNames(1) == 3 && patternNames(1) == 3 &&
           guardNames(1) == 2 && inLambda(1) == 3 && inGenericLambda() == 3);
}
