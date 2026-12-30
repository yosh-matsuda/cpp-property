/*========================================================*
|  cpp-property                                           |
|  https://github.com/yosh-matsuda/cpp-property           |
|                                                         |
|  Copyright (c) 2023-2026 Yoshiki Matsuda @yosh-matsuda  |
|                                                         |
|  This software is released under the MIT License.       |
|  https://opensource.org/license/mit/                    |
=========================================================*/

// Optional: formats a property like its value with std::format.

#pragma once
#include <format>
#include <utility>
#include "cpp_property.hpp"

namespace cpp_property::detail
{
    template <typename Property, typename Char>
    struct property_formatter : std::formatter<value_t<Property>, Char>
    {
        // Base is a template parameter, so that a type without a formatter is not an error until format is called
        template <typename Context, typename Base = std::formatter<value_t<Property>, Char>>
        auto format(const Property& property, Context& context) const
            -> decltype(std::declval<const Base&>().format(property(), context))
        {
            return Base::format(property(), context);
        }
    };
}  // namespace cpp_property::detail

template <typename Owner, typename Access, typename Char>
struct std::formatter<cpp_property::detail::property<Owner, Access>, Char>
    : cpp_property::detail::property_formatter<cpp_property::detail::property<Owner, Access>, Char>
{
};
template <typename Owner, typename Access, typename Associated, typename Char>
struct std::formatter<cpp_property::detail::auto_field<Owner, Access, Associated>, Char>
    : cpp_property::detail::property_formatter<cpp_property::detail::auto_field<Owner, Access, Associated>, Char>
{
};
template <typename Owner, typename Access, typename Associated, typename Char>
struct std::formatter<cpp_property::detail::auto_property<Owner, Access, Associated>, Char>
    : cpp_property::detail::property_formatter<cpp_property::detail::auto_property<Owner, Access, Associated>, Char>
{
};
template <typename Owner, typename Access, typename Associated, typename Char>
struct std::formatter<cpp_property::detail::restricted_property<Owner, Access, Associated>, Char>
    : cpp_property::detail::property_formatter<cpp_property::detail::restricted_property<Owner, Access, Associated>,
                                               Char>
{
};
