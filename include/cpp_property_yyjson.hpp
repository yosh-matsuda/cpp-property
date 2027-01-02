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
#include <concepts>
#include <cpp_yyjson.hpp>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include "cpp_property.hpp"

namespace cpp_property::detail
{
    template <typename... Ts>
    struct type_list
    {
    };

    // The types of the values that a value of this type consists of
    template <typename T>
    struct contents
    {
        using type = type_list<>;
    };
    template <std::ranges::range T>
    requires (!std::same_as<T, std::string_view>)
    struct contents<T>
    {
        using type = type_list<std::ranges::range_value_t<T>>;
    };
    template <typename T>
    struct contents<std::optional<T>>
    {
        using type = type_list<T>;
    };
    template <typename T>
    struct contents<yyjson::nullable<T>>
    {
        using type = type_list<T>;
    };
    template <typename T>
    struct contents<yyjson::indirect<T>>
    {
        using type = type_list<T>;
    };
    template <typename T, typename Caster>
    struct contents<yyjson::with_caster<T, Caster>>
    {
        using type = type_list<T>;
    };
    template <typename T>
    struct contents<std::shared_ptr<T>>
    {
        using type = type_list<T>;
    };
    template <typename T, typename Deleter>
    struct contents<std::unique_ptr<T, Deleter>>
    {
        using type = type_list<T>;
    };
    template <typename T, typename U>
    struct contents<std::pair<T, U>>
    {
        using type = type_list<T, U>;
    };
    template <typename... Ts>
    struct contents<std::tuple<Ts...>>
    {
        using type = type_list<Ts...>;
    };
    template <typename... Ts>
    struct contents<std::variant<Ts...>>
    {
        using type = type_list<Ts...>;
    };

    // Whether a value of this type refers to the JSON, which does not exist any more after yyjson::read. cpp-yyjson
    // checks this for a field, but not for a type with a caster. Seen stops at a type that contains itself.
    template <typename T, typename... Seen>
    consteval bool refers_to_json()
    {
        if constexpr (std::same_as<T, std::string_view> || std::same_as<T, const char*> || std::same_as<T, char*> ||
                      std::same_as<T, yyjson::json_view>)
            return true;
        else if constexpr ((std::same_as<T, Seen> || ...))
            return false;
        else
            return []<typename... Ts>(type_list<Ts...>) {
                return (refers_to_json<std::remove_cv_t<Ts>, T, Seen...>() || ...);
            }(typename contents<T>::type());
    }

    // std::is_copy_constructible is also true for a std::vector of a type that cannot be copied.
    template <typename T, typename... Seen>
    consteval bool is_copyable()
    {
        if constexpr ((std::same_as<T, Seen> || ...))
            return true;
        else if constexpr (!std::is_copy_constructible_v<T>)
            return false;
        else
            return []<typename... Ts>(type_list<Ts...>) {
                return (is_copyable<std::remove_cv_t<Ts>, T, Seen...>() && ...);
            }(typename contents<T>::type());
    }

    // MSVC evaluates yyjson::castable for a std::map as false in the constraint of a caster, and it keeps this result
    // for the rest of the program. Without the check, a type that cannot be read fails at the assertion in from_json.
    template <typename T>
    concept readable_value =
#if defined(_MSC_VER) && !defined(__clang__)
        true;
#else
        yyjson::castable<yyjson::reader::const_value_ref, T>;
#endif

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
    auto holds_its_value(const auto_field<Owner*, Access, Associated>&) -> std::true_type;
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
    {
        if constexpr (decltype(cpp_property::detail::holds_its_value(property))::value ||
                      (std::is_lvalue_reference_v<decltype(property())> &&
                       !cpp_property::detail::is_copyable<value_type>()))
            return std::cref(property());
        else
            return property();
    }
    static void from_json(Property& property, typename source::type value)
    requires (!cpp_property::detail::refers_to_json<value_type>()) &&
             cpp_property::detail::readable_value<typename source::type> &&
             requires { property = source::convert(value); }
    {
        // finds also a structure with a member that refers to the JSON, but cannot be a constraint of a recursive type
        static_assert(yyjson::readable<value_type>,
                      "the value refers to text of the JSON or contains a type that cannot be read");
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

// cpp-yyjson inspects a caster by the address of to_json, so a caster has only one.
template <cpp_property::property_type Property>
requires std::is_array_v<cpp_property::value_t<Property>>
struct yyjson::caster<Property>
{
    static void to_json(yyjson::array_emitter& out, const Property& property)
    {
        cpp_property::detail::write_array(out, property());
    }
};

// The hidden member in front of a property with a setter is not a part of the JSON.
template <typename Owner, typename Access>
struct yyjson::caster<cpp_property::detail::copy_mark<Owner, Access>>
{
    static constexpr bool skip = true;
};
