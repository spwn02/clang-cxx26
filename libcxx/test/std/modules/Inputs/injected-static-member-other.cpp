#include <optional>
#include <string>
#include <string_view>
import defs;

const int* otherValue() { return &Injected<char>::value; }
const std::string_view* otherLayout() { return &Injected<char>::layout; }
int* otherVariable() { return &Injected<char>::variable; }
const int* otherDirect() { return &Direct<char>::value; }
const int* otherNotTemplate() { return &NotTemplate::value; }
const int* otherArray() { return Injected<char>::array; }
const std::optional<int>* otherOptional() { return &Injected<char>::optional; }
std::string* otherString() { return &Injected<char>::string; }
std::string* otherThreadLocal() { return &Injected<char>::threadLocal; }
