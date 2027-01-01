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
#include <array>
#include <concepts>
#include <cpp_yyjson.hpp>
#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include "cpp_property.hpp"

namespace cpp_property::detail
{
    // Whether a value of this type refers to the JSON, which does not exist any more after yyjson::read. cpp-yyjson
    // checks this for a field, but not for a type with a caster.
    template <typename T>
    inline constexpr bool refers_to_json = std::same_as<T, std::string_view> || std::same_as<T, const char*> ||
                                           std::same_as<T, char*> || std::same_as<T, yyjson::json_view>;
    template <typename T>
    inline constexpr bool refers_to_json<const T> = refers_to_json<T>;
    template <template <typename...> typename Template, typename... Ts>
    inline constexpr bool refers_to_json<Template<Ts...>> =
        std::same_as<Template<Ts...>, std::string_view> || (refers_to_json<Ts> || ...);
    template <typename T, std::size_t N>
    inline constexpr bool refers_to_json<std::array<T, N>> = refers_to_json<T>;

    // The type that is read for a property. A std::optional is read as its content, because presence_type already
    // handles a null that means an absent key. Another null is a value of the content.
    template <typename Value>
    struct json_source
    {
        using type = Value;
        static constexpr Value&& convert(Value& value) noexcept { return std::move(value); }
    };
    template <typename T>
    struct json_source<std::optional<T>>
    {
        using type = T;
        static constexpr std::optional<T> convert(T& value)
        {
            return std::optional<T>(std::in_place, std::move(value));
        }
    };

    template <typename Owner, typename Access, typename Associated>
    auto holds_its_value(const auto_field<Owner, Access, Associated>&) -> std::true_type;
    auto holds_its_value(...) -> std::false_type;

    template <typename T, std::size_t N>
    void write_array(yyjson::array_emitter& out, const T (&array)[N])  // NOLINT
    {
        for (const T& element : array)
        {
            if constexpr (std::is_array_v<T>)
                out.emplace_back_array([&](yyjson::array_emitter& inner) { write_array(inner, element); });
            else
                out.emplace_back(element);
        }
    }
}  // namespace cpp_property::detail

// A property is written as its value. It is read with its setter, so that the setter checks the value of the JSON.
template <cpp_property::property_type Property>
struct yyjson::caster<Property>
{
    using value_type = cpp_property::value_t<Property>;
    // whether a key can be absent, and whether null means that it is absent, as for a field of this type
    using presence_type = value_type;
    using source = cpp_property::detail::json_source<value_type>;

    // std::cref avoids a copy. The reference that another getter returns can become invalid when a getter is called
    // again.
    static auto to_json(const Property& property)
    requires (!std::is_array_v<value_type>)
    {
        if constexpr (decltype(cpp_property::detail::holds_its_value(property))::value ||
                      (std::is_lvalue_reference_v<decltype(property())> && !std::is_copy_constructible_v<value_type>))
            return std::cref(property());
        else
            return property();
    }
    static void to_json(yyjson::array_emitter& out, const Property& property)
    requires std::is_array_v<value_type>
    {
        cpp_property::detail::write_array(out, property());
    }
    static void from_json(Property& property, typename source::type value)
    requires (!std::is_array_v<value_type>) && (!cpp_property::detail::refers_to_json<value_type>) &&
             yyjson::castable<yyjson::reader::const_value_ref, typename source::type> &&
             requires { property = source::convert(value); }
    {
        property = source::convert(value);
    }
    static bool should_omit(const Property& property)
    requires requires(const value_type& value) {
        { yyjson::caster<value_type>::should_omit(value) } -> std::convertible_to<bool>;
    }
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
