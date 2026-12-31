/*========================================================*
|  cpp-property                                           |
|  https://github.com/yosh-matsuda/cpp-property           |
|                                                         |
|  Copyright (c) 2023-2026 Yoshiki Matsuda @yosh-matsuda  |
|                                                         |
|  This software is released under the MIT License.       |
|  https://opensource.org/license/mit/                    |
=========================================================*/

// Optional: reads and writes properties as JSON with cpp-yyjson 2.8 or later
// (https://github.com/yosh-matsuda/cpp-yyjson).

#pragma once
#include <cpp_yyjson.hpp>
#include <functional>
#include <type_traits>
#include <utility>
#include "cpp_property.hpp"

// A property is written as its value. It is read with its setter, so that the setter checks the value of the JSON.
template <cpp_property::property_type Property>
struct yyjson::caster<Property>
{
    using value_type = cpp_property::value_t<Property>;
    // whether a key can be absent, and whether null means that it is absent, as for a field of this type
    using presence_type = value_type;

    // std::cref avoids a copy of the value
    static auto to_json(const Property& property)
    {
        if constexpr (std::is_lvalue_reference_v<decltype(property())>)
            return std::cref(property());
        else
            return property();
    }
    static void from_json(Property& property, value_type value)
    requires requires { property = std::move(value); }
    {
        property = std::move(value);
    }
    static bool should_omit(const Property& property)
    requires requires { yyjson::caster<value_type>::should_omit(property()); }
    {
        return yyjson::caster<value_type>::should_omit(property());
    }
};

// The hidden member in front of a property with a setter is not a part of the JSON.
template <typename Owner, typename Access>
struct yyjson::caster<cpp_property::detail::copy_mark<Owner, Access>>
{
    static constexpr bool skip = true;
};
