#include <lyra/lyra.hpp>
#include <args.h>
#include <string>
args!(cli {
  -v --verbose             "Print more output";
  -n --count <N: int> = 3  "How many times";
  --dry-run                "Do nothing";
  <input: std::string>     "Input file";
});
int use(cli::options& o) { return o.count + o.dry_run + o.verbose + o.input.size(); }
args!(dup { -v --verbose "a"; -v --version "b"; });
args!(typing { --size <S: i> "x"; });
bool dup_verbose(dup::options& o) { return o.verbose; }
