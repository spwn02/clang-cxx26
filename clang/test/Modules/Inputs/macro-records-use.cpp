#include <__meta/token_locations.h>
import MacroRecords;

#ifdef CASE_INVOCATION
int r = rec!(t);
// INVOCATION: macro-records-use.cpp:[[# @LINE - 1]]:9: remark: macro invocation status=0 expansion=1 truncated=0
#endif
