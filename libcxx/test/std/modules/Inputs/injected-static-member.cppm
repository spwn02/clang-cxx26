module;

#include <array>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

export module defs;

export union Union {
  char small;
  long large;
};
export struct BitFields {
  unsigned a : 3;
  unsigned b : 7;
};

export template <class T>
struct Injected {
  consteval {
    std::meta::queue_injection(^^{
      static constexpr int value = 42;
      inline static constexpr std::string_view layout = "payload niche";
      inline static int variable = sizeof(T);
      static constexpr const char* text = layout.data();

      // The type of the initializer is not the one of the variable in memory.
      static constexpr int array[100]                                = {1};
      static constexpr std::optional<int> optional                   = 3;
      static constexpr std::optional<std::string_view> optionalEmpty = {};
      static constexpr std::variant<int, char> variant               = 'c';
      static constexpr Union union_                                  = {.large = 5};
      static constexpr std::array<Union, 2> unions                   = {Union{.large = 6}, Union{.small = 'd'}};
      static constexpr BitFields bitFields                           = {2, 9};
      static inline std::string string                               = "a string that is longer than the small buffer";
      static inline thread_local std::string threadLocal             = "thread_local";
    });
  }
};

export template <class T>
struct Direct {
  static constexpr int value = 42;
  inline static constexpr std::string_view layout = "payload niche";
  inline static int variable = sizeof(T);
};

export struct NotTemplate {
  consteval { std::meta::queue_injection(^^{ static constexpr int value = 42; }); }
};
