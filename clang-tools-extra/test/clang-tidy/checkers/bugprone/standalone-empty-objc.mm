// RUN: %check_clang_tidy -std=c++20 %s bugprone-standalone-empty %t -- -- -fno-objc-arc

@interface Obj
@end

struct Wrapper {};
struct Holder {
  Obj *empty() const;
};

// `empty` takes a record and returns an object.
Obj *empty(const Wrapper &);

// The operand of `@synchronized`, `@throw` and the collection of a
// fast-enumeration loop are used values.
void used_values(Wrapper w, Holder h) {
  @synchronized(empty(w)) {
  }
  @synchronized(h.empty()) {
  }
  @try {
    @throw empty(w);
  } @catch (id e) {
  }
  @try {
    @throw h.empty();
  } @catch (id e) {
  }
  for (id x in empty(w)) {
    (void)x;
  }
}

// The body of a fast-enumeration loop is a statement of its own.
void discarded(Wrapper w, Holder h) {
  for (id x in empty(w))
    h.empty();
  // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
  @autoreleasepool {
    empty(w);
    // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: ignoring the result of 'empty' [bugprone-standalone-empty]
  }
}
