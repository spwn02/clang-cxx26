// -*- C++ -*-
//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef _LIBCPP___RANGES_SLICE_H
#define _LIBCPP___RANGES_SLICE_H

#include <__concepts/convertible_to.h>
#include <__config>
#include <__functional/bind_back.h>
#include <__ranges/concepts.h>
#include <__ranges/drop_view.h>
#include <__ranges/range_adaptor.h>
#include <__ranges/take_view.h>
#include <__iterator/concepts.h>
#include <__iterator/incrementable_traits.h>
#include <__utility/forward.h>

#if !defined(_LIBCPP_HAS_NO_PRAGMA_SYSTEM_HEADER)
#  pragma GCC system_header
#endif

_LIBCPP_PUSH_MACROS
#include <__undef_macros>

_LIBCPP_BEGIN_NAMESPACE_STD

#if _LIBCPP_STD_VER >= 29

namespace ranges {
namespace views {
namespace __slice {

// P3216 (design of R5; adopted revision R6 is not yet published): views::slice(E, F, G) is
// views::take(views::drop(E, F), G - F), with F and G converted to range_difference_t<E> once.
struct __fn {
  template <class _Range, class _Fn, class _Gn, class _Dist = range_difference_t<_Range>>
    requires(viewable_range<_Range> && convertible_to<_Fn, _Dist> && convertible_to<_Gn, _Dist>)
  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto operator()(_Range&& __range, _Fn&& __f, _Gn&& __g) const
      -> decltype(views::take(views::drop(std::forward<_Range>(__range), _Dist(std::forward<_Fn>(__f))),
                              _Dist(std::forward<_Gn>(__g)) - _Dist(std::forward<_Fn>(__f)))) {
    const _Dist __first = static_cast<_Dist>(std::forward<_Fn>(__f));
    const _Dist __last  = static_cast<_Dist>(std::forward<_Gn>(__g));
    return views::take(views::drop(std::forward<_Range>(__range), __first), __last - __first);
  }

  template <class _Fn, class _Gn>
  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto operator()(_Fn&& __f, _Gn&& __g) const {
    return __pipeable(std::__bind_back(*this, std::forward<_Fn>(__f), std::forward<_Gn>(__g)));
  }
};

} // namespace __slice

inline namespace __cpo {
inline constexpr auto slice = __slice::__fn{};
} // namespace __cpo
} // namespace views
} // namespace ranges

#endif // _LIBCPP_STD_VER >= 29

_LIBCPP_END_NAMESPACE_STD

_LIBCPP_POP_MACROS

#endif // _LIBCPP___RANGES_SLICE_H
