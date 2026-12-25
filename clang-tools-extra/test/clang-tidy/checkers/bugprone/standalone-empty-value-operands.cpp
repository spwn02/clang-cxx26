// RUN: %check_clang_tidy -std=c++29 %s bugprone-standalone-empty %t

namespace std {
template <typename T>
struct vector {
  bool empty() const;
};

template <typename T>
struct vector_with_clear {
  bool empty();
  void clear();
};

template <typename T, unsigned N>
struct inplace_vector {
  constexpr bool empty() const { return true; }
};

template <typename T>
bool empty(T &&);

template <typename R, typename... Args> struct coroutine_traits {
  using promise_type = typename R::promise_type;
};
template <typename Promise = void> struct coroutine_handle {
  static coroutine_handle from_address(void *) noexcept;
};
template <> struct coroutine_handle<void> {
  static coroutine_handle from_address(void *) noexcept;
  coroutine_handle() = default;
  template <typename Promise> coroutine_handle(coroutine_handle<Promise>) noexcept;
};
struct suspend_never {
  bool await_ready() noexcept;
  void await_suspend(coroutine_handle<>) noexcept;
  void await_resume() noexcept;
};
} // namespace std

// The operand of `do_return`, `co_return`, an asm statement and a contract
// assertion is a used value, so the result of `empty()` there must not be reported.

bool member_call() {
  std::vector<int> vec;
  return do {
    do_return vec.empty();
  };
}

bool non_member_call() {
  std::vector<int> vec;
  return do {
    do_return std::empty(vec);
  };
}

bool nested_in_control_flow(int n) {
  std::vector<int> vec;
  return do {
    if (n > 0)
      do_return vec.empty();
    do_return !vec.empty();
  };
}

bool as_initializer() {
  std::vector<int> vec;
  const bool b = do {
    int unused = 0;
    (void)unused;
    do_return vec.empty();
  };
  return b;
}

void in_constant_expression() {
  static_assert(do {
    std::inplace_vector<int, 4> vec;
    do_return vec.empty();
  });
}

template <typename T>
bool in_template() {
  std::vector<T> vec;
  return do {
    do_return vec.empty();
  };
}

bool instantiate() { return in_template<int>(); }

struct task {
  struct promise_type {
    task get_return_object();
    std::suspend_never initial_suspend() noexcept;
    std::suspend_never final_suspend() noexcept;
    void return_value(bool);
    void unhandled_exception();
  };
};

task co_return_operand() {
  std::vector<int> vec;
  co_return vec.empty();
}

task co_return_non_member() {
  std::vector<int> vec;
  co_return std::empty(vec);
}

void asm_operands(bool &out) {
  std::vector<int> vec;
  asm volatile("" ::"r"(vec.empty()));
  asm volatile("" : "=r"(out) : "r"(std::empty(vec)));
}

// A contract assertion consumes its predicate. In particular `post(empty())`
// inside `clear()` must not be rewritten into `post(clear())`.

bool contract_assert_operand() {
  std::vector<int> vec;
  contract_assert(vec.empty());
  contract_assert(std::empty(vec));
  return true;
}

bool pre_operand(std::vector<int> &vec) pre(vec.empty()) { return true; }

struct resettable {
  bool empty() const;
  void clear() post(empty());
  void reset() post(std::empty(*this));
};

// A statement that discards the result inside a `do` expression is still wrong.

bool discarded_inside_do_expr() {
  std::vector<int> vec;
  std::vector_with_clear<int> clearable;
  return do {
    vec.empty();
    // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
    clearable.empty();
    // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: ignoring the result of 'empty()'; did you mean 'clear()'?  [bugprone-standalone-empty]
    // CHECK-FIXES: clearable.clear();
    std::empty(vec);
    // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: ignoring the result of 'std::empty' [bugprone-standalone-empty]
    do_return vec.empty();
  };
}

void discarded_outside_do_expr() {
  std::vector<int> vec;
  vec.empty();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: ignoring the result of 'empty()' [bugprone-standalone-empty]
}
