//===--- InstantiationContexts.h - Which instantiation is going on --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_SEMA_INSTANTIATIONCONTEXTS_H
#define LLVM_CLANG_LIB_SEMA_INSTANTIATIONCONTEXTS_H

#include "clang/Sema/Sema.h"
#include "llvm/ADT/STLExtras.h"

namespace clang {

/// Whether a template is being instantiated, as Sema::inTemplateInstantiation
/// says, but not for the copies of the code of an expansion statement alone.
///
/// What is not diagnosed in the specialization of a template, as it is in the
/// template (a comparison that is always true for the types of the
/// specialization, the conversion of a lambda to bool), is diagnosed in the
/// copies of the code of an expansion statement in a function that is not a
/// template: the code is the function's own, and the pattern of the statement
/// is not checked for what depends on the element (`v == v`, in
/// `template for (auto v : ...)`), which is told in the copies only. They are
/// an instantiation for what else is one of a template (the numbering of the
/// lambdas in them, the lookup of the names), and are not one here: use this
/// for a warning that a template does not give, not for what the
/// instantiation changes in the meaning of the code.
inline bool inTemplateInstantiationOutsideExpansionStmt(const Sema &S) {
  return llvm::any_of(
      S.CodeSynthesisContexts, [](const Sema::CodeSynthesisContext &Ctx) {
        return Ctx.isInstantiationRecord() &&
               Ctx.Kind !=
                   Sema::CodeSynthesisContext::ExpansionStmtInstantiation;
      });
}

} // namespace clang

#endif // LLVM_CLANG_LIB_SEMA_INSTANTIATIONCONTEXTS_H
