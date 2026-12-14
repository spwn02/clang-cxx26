// RUN: rm -rf %t && mkdir -p %t && split-file %s %t
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include --precompile -o %t/shopq-schema.pcm -x c++-module %t/schema.cppm
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include --precompile -fmodule-file=shopq:schema=%t/shopq-schema.pcm -o %t/shopq.pcm -x c++-module %t/shopq.cppm
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Werror -fmodule-file=shopq:schema=%t/shopq-schema.pcm -fmodule-file=shopq=%t/shopq.pcm %t/importer.cpp
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include --precompile -Rmacro-role -fmodule-file=shopq:schema=%t/shopq-schema.pcm -o %t/bad.pcm -x c++-module %t/bad.cppm 2>&1 | FileCheck %s --check-prefix=BAD --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'

// BAD: bad.cppm:10:36: error: unknown column 'agee' in 'users'; did you mean 'age'?
// BAD: bad.cppm:10:29: remark: macro role kind=24 modifiers=0 expansion=
// BAD: bad.cppm:10:41: remark: macro role kind=24 modifiers=0 expansion=
// BAD: bad.cppm:10:46: remark: macro role kind=8 modifiers=0 expansion=
// BAD: bad.cppm:10:52: remark: macro role kind=24 modifiers=0 expansion=
// BAD: bad.cppm:10:58: remark: macro role kind=6 modifiers=0 expansion=
// BAD: bad.cppm:10:64: remark: macro role kind=25 modifiers=0 expansion=

// sql! inside a named module (a query with an unknown column still delivers
// the roles set before the error): the schema is an exported partition, the module
// exports a function built from a sql! query, and an importer calls it.

//--- schema.cppm
module;
#include <string>
export module shopq:schema;
export namespace shop {
struct users {
  std::string name;
  int age;
  std::string email;
};
} // namespace shop

//--- shopq.cppm
module;
#include <sql.h>
#include <span>
#include <string>
#include <tuple>
#include <vector>
export module shopq;
export import :schema;
export std::vector<std::tuple<std::string, int>> adults(std::span<const shop::users> rows) {
  auto query = sql!<^^shop>(SELECT name, age FROM users WHERE age > 17);
  return query.run(rows);
}

//--- importer.cpp
#include <span>
#include <string>
#include <tuple>
#include <vector>
import shopq;

std::size_t count(const std::vector<shop::users>& all) {
  return adults(all).size();
}

//--- bad.cppm
module;
#include <sql.h>
#include <span>
#include <string>
#include <tuple>
#include <vector>
export module shopq;
export import :schema;
export auto broken(std::span<const shop::users> rows) {
  auto query = sql!<^^shop>(SELECT agee FROM users WHERE age > 17);
  return query.run(rows);
}
