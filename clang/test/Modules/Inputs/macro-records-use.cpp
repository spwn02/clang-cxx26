#include <__meta/token_locations.h>
import MacroRecords;

#ifdef CASE_INVOCATION
int r = rec!(t);
// INVOCATION: macro-records-use.cpp:[[# @LINE - 1]]:9: remark: macro invocation status=0 expansion=1 truncated=0
#endif

#ifdef CASE_REFERENCE
int r = refer!(thing);
// REFERENCE: macro-records-use.cpp:[[# @LINE - 1]]:16:{[[# @LINE - 1]]:16-[[# @LINE - 1]]:21}: remark: macro reference entity='hdr::thing' rename=1 expansion=1
// REFERENCE: macro-records-use.cpp:[[# @LINE - 2]]:9:{[[# @LINE - 2]]:9-[[# @LINE - 2]]:22}: remark: macro invocation status=0 expansion=1 truncated=0
#endif

#ifdef CASE_HOVER
int r = hint!(thing);
// HOVER: macro-records-use.cpp:[[# @LINE - 1]]:15:{[[# @LINE - 1]]:15-[[# @LINE - 1]]:20}: remark: macro hover text=from the header expansion=1
// HOVER: macro-records-use.cpp:[[# @LINE - 2]]:9:{[[# @LINE - 2]]:9-[[# @LINE - 2]]:21}: remark: macro invocation status=0 expansion=1 truncated=0
#endif

#ifdef CASE_LINK
int r = linked!(a a);
// LINK: macro-records-use.cpp:[[# @LINE - 1]]:19:{[[# @LINE - 1]]:19-[[# @LINE - 1]]:20}{[[# @LINE - 1]]:17-[[# @LINE - 1]]:18}: remark: macro link expansion=1
// LINK: macro-records-use.cpp:[[# @LINE - 2]]:9:{[[# @LINE - 2]]:9-[[# @LINE - 2]]:21}: remark: macro invocation status=0 expansion=1 truncated=0
#endif
