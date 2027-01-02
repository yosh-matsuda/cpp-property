/*========================================================*
|  cpp-property version v2.0.0                            |
|  https://github.com/yosh-matsuda/cpp-property           |
|                                                         |
|  Copyright (c) 2023-2026 Yoshiki Matsuda @yosh-matsuda  |
|                                                         |
|  This software is released under the MIT License.       |
|  https://opensource.org/license/mit/                    |
=========================================================*/

#pragma once
#define CPP_PROPERTY_VERSION 20000  // major * 10000 + minor * 100 + patch

#if defined(_MSVC_TRADITIONAL) && _MSVC_TRADITIONAL
#error "cpp-property needs the conforming preprocessor of MSVC: /Zc:preprocessor"
#endif

// __cplusplus of MSVC is outdated by default
#if defined(_MSVC_LANG)
#define CPP_PROPERTY_CPLUSPLUS_ _MSVC_LANG
#else
#define CPP_PROPERTY_CPLUSPLUS_ __cplusplus
#endif

#include <bit>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#if CPP_PROPERTY_CPLUSPLUS_ > 202002L && __has_include(<expected>)
#include <expected>
#endif

// The macros need the type of the enclosing class. C++26 reflection gives it directly, older standards need friend
// injection. With CPP_PROPERTY_EXPLICIT_OWNER, each class names itself with prop_owner(Class) instead.
#if !defined(CPP_PROPERTY_EXPLICIT_OWNER) && defined(__cpp_impl_reflection) && __has_include(<meta>)
#include <meta>
#define CPP_PROPERTY_HAS_REFLECTION_ 1
#else
#define CPP_PROPERTY_HAS_REFLECTION_ 0
#endif

// MSVC 19.52 places members of a derived class at the address of members of its base class if both have empty members
// with
// [[msvc::no_unique_address]]. Without the attribute, each of them takes one byte.
#if defined(_MSC_VER)
#define CPP_PROPERTY_NO_UNIQUE_ADDRESS_
#else
#define CPP_PROPERTY_NO_UNIQUE_ADDRESS_ [[no_unique_address]]
#endif

#if defined(__cpp_deleted_function) && CPP_PROPERTY_CPLUSPLUS_ > 202302L
#define CPP_PROPERTY_DELETE_(reason) delete (reason)
#else
#define CPP_PROPERTY_DELETE_(reason) delete
#endif

#if defined(_MSC_VER)
#define CPP_PROPERTY_ALWAYS_INLINE_ [[msvc::forceinline]]
#else
#define CPP_PROPERTY_ALWAYS_INLINE_ [[gnu::always_inline]]
#endif

namespace cpp_property::detail
{
#if !CPP_PROPERTY_HAS_REFLECTION_ && !defined(CPP_PROPERTY_EXPLICIT_OWNER)
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnon-template-friend"
#endif
    // Friend injection: instantiating owner_store defines the function that owner_slot declares, which records the type
    // of `this` under Tag.
    template <typename Tag>
    struct owner_slot
    {
        friend auto stored_owner(owner_slot<Tag>);
    };
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
    template <typename Tag, typename This>
    struct owner_store
    {
        friend auto stored_owner(owner_slot<Tag>) { return This{}; }
        using type = void;
    };
    template <typename Tag>
    using stored_owner_t = std::remove_pointer_t<decltype(stored_owner(owner_slot<Tag>{}))>;
#endif

    // The return types of deleted functions. Compilers show them, whereas the reason of a deleted function needs C++26.
    struct the_object_is_const;
    struct this_property_is_read_only;
    struct this_property_has_no_setter_for_this_value;
    struct write_two_parentheses_to_call_the_value;
    struct store_the_object_in_a_variable;

    // Whether a property has been declared. `struct name` declares an incomplete class if there is none.
    template <typename Access>
    concept is_declared = requires { sizeof(Access); };
    struct missing_property
    {
        using owner = missing_property;
        using result_type = int;
        template <typename Owner>
        static auto getter() -> int (Owner::*)() const;
        template <typename Owner>
        static constexpr bool set_is_noexcept()
        {
            return false;
        }
    };
    template <typename Access>
    struct base_access
    {
        static_assert(
            is_declared<Access>,
            "no base class has a property with this name; if the base class depends on a template parameter, write "
            "the type: prop_override_get(name, type) or prop_override_set(name, type value)");
        using type = missing_property;
    };
    template <is_declared Access>
    struct base_access<Access>
    {
        using type = Access;
    };

    // The field of a property that is not declared by prop_auto.
    struct no_field
    {
    };
    inline constexpr no_field no_field_value;
    // It is empty, so passing it by value costs nothing.
    template <typename Field>
    using field_parameter_t = std::conditional_t<std::same_as<Field, no_field>, no_field, Field&>;

    // Takes the type that the user writes in front of prop_auto from the helper that it declares.
    template <typename Helper>
    struct written_type;
    template <typename Owner, typename Result>
    struct written_type<Result (Owner::*)(int)>
    {
        static_assert(!std::is_rvalue_reference_v<Result>, "a property cannot be an rvalue reference");
        using type = Result;
    };
    template <typename Result>
    struct written_type<Result (*)(int)>
    {
        static_assert(!std::same_as<Result, Result>, "a property cannot be static");
        using type = Result;
    };
    template <typename Helper>
    using written_type_t = typename written_type<Helper>::type;

    // Finds the object that contains a property. A property is a direct member of Owner, so the pointer to member holds
    // the distance between the two. This relies on the representation of pointers, as container_of in C does.
    template <typename Owner, typename Property>
    [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ inline Owner* owner_of(const Property* property,
                                                                     Property Owner::* member) noexcept
    {
#if defined(_MSC_VER)
        // The size depends on the inheritance of Owner and on /vmg. The distance always comes first.
        struct Representation
        {
            std::int32_t values[sizeof(member) / sizeof(std::int32_t)];
        };
        const auto distance = std::bit_cast<Representation>(member).values[0];
#else
        const auto distance = __builtin_bit_cast(std::ptrdiff_t, member);
#endif
        return reinterpret_cast<Owner*>(reinterpret_cast<std::uintptr_t>(property) -  // NOLINT
                                        static_cast<std::uintptr_t>(distance));
    }

    // prop_set declares Owner::cpp_property_setter(Access, parameter). These concepts are checked outside of the owner,
    // so they do not find a setter that is declared in a private section. Access::find_setter does.
    template <typename Access>
    concept has_any_setter = requires { cpp_property_has_setter<void>(Access{}); };
    template <typename Owner, typename Access, typename Value>
    concept takes_directly = has_any_setter<Access> && decltype(Access::template find_setter<Owner, Value>(0))::value;
    template <typename Owner, typename Access, typename Value>
    concept takes_directly_from_all =
        requires(Value&& value) { Owner::cpp_property_setter(Access{}, static_cast<Value&&>(value)); };

    template <typename Owner, typename Access>
    concept has_named_type =
        requires { typename Access::result_type; } || requires { Access::template getter<Owner>(); };

    // whether a setter has a parameter that can hold every value of the arithmetic type T
    template <typename U, typename T>
    concept holds = std::is_convertible_v<T, U> && (requires(T value) { U{value}; } ||
                                                    (std::integral<T> && std::floating_point<U> &&
                                                     std::numeric_limits<U>::digits >= std::numeric_limits<T>::digits));
    template <typename T>
    struct held_value
    {
        template <holds<T> U>
        operator U() const;  // NOLINT
    };
    template <typename T>
    struct exactly
    {
        template <std::same_as<T> U>
        operator U() const;  // NOLINT
    };
    template <typename Owner, typename Access, typename Value>
    concept holds_all_values =
        takes_directly<Owner, Access, exactly<Value>> || takes_directly<Owner, Access, held_value<Value>>;

    // std::string can be assigned from std::string_view, although there is no implicit conversion. A property with a
    // setter behaves in the same way. A value of another meaning, such as a number for std::string, is not accepted.
    template <typename Field, typename Value>
    concept takes_value = std::is_assignable_v<Field&, Value> && std::is_constructible_v<Field, Value>;
    template <typename Owner, typename Access>
    struct setter_value;
    template <typename Owner, typename Access>
    using setter_value_t = typename setter_value<Owner, Access>::type;
    template <typename Owner, typename Access, typename Value>
    concept takes_converted = has_any_setter<Access> && (!takes_directly<Owner, Access, Value>) &&
                              has_named_type<Owner, Access> && takes_value<setter_value_t<Owner, Access>, Value>;

    template <typename Owner, typename Access, typename Value>
    concept has_setter =
        takes_directly<Owner, Access, Value> ||
        (takes_converted<Owner, Access, Value> && takes_directly<Owner, Access, setter_value_t<Owner, Access>>);
    template <typename Owner, typename Access, typename Value>
    concept has_public_setter = takes_directly_from_all<Owner, Access, Value> ||
                                (takes_converted<Owner, Access, Value> &&
                                 takes_directly_from_all<Owner, Access, setter_value_t<Owner, Access>>);
    template <typename Owner, typename Access, typename Value>
    concept has_private_setter = has_setter<Owner, Access, Value> && (!has_public_setter<Owner, Access, Value>);

    // An assignment of a property that a person writes calls the getter and the setter, whereas the assignment of its
    // owner copies the fields and must not call them. Both are the same call for the property. Therefore, an empty
    // copy_mark is declared in front of each property. The assignment of the owner assigns the members in the order of
    // their declaration, so the mark announces to the property that the owner is being assigned. The variable has its
    // own type, so that the compiler knows that a setter does not modify it.
    enum class assigned_property : std::uintptr_t
    {
        none = 0
    };
    inline constinit thread_local assigned_property assigned_with_owner = assigned_property::none;

    [[nodiscard]] inline assigned_property assigned_property_of(const void* property) noexcept
    {
        return static_cast<assigned_property>(reinterpret_cast<std::uintptr_t>(property));  // NOLINT
    }

    CPP_PROPERTY_ALWAYS_INLINE_ inline void announce_owner_assignment(const void* property) noexcept
    {
        assigned_with_owner = assigned_property_of(property);
    }
    [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ inline bool is_owner_assignment(const void* property) noexcept
    {
        // the first condition does not depend on the property, so it can leave a loop
        if (assigned_with_owner == assigned_property::none) [[likely]]
            return false;
        if (assigned_with_owner != assigned_property_of(property)) return false;
        assigned_with_owner = assigned_property::none;
        return true;
    }

    // The same applies to the comparisons. The defaulted comparison of the owner compares its fields. It must not call
    // the getters, which could even call the comparison again.
    inline constinit thread_local assigned_property compared_with_owner = assigned_property::none;
    [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ inline bool is_owner_comparison(const void* property) noexcept
    {
        if (compared_with_owner == assigned_property::none) [[likely]]
            return false;
        if (compared_with_owner != assigned_property_of(property)) return false;
        compared_with_owner = assigned_property::none;
        return true;
    }

    // Some compilers can tell the two apart at compile time, so nothing happens at run time. They evaluate a default
    // template argument of the operator in the context of the caller. The standard does not guarantee it. Therefore,
    // caller_probe checks it at compile time, and the mark announces the assignment at run time if it does not work.
#if CPP_PROPERTY_HAS_REFLECTION_
    consteval bool is_defaulted_operator(std::meta::info scope)
    {
        return std::meta::is_operator_function(scope) && std::meta::is_defaulted(scope);
    }
#define CPP_PROPERTY_TELLS_CALLER_ 1
#define CPP_PROPERTY_REGISTER_CALLER_(Owner) false
#define CPP_PROPERTY_CALLED_BY_OWNER_(Owner) \
    ::cpp_property::detail::is_defaulted_operator(::std::meta::access_context::current().scope())
#elif defined(__GNUC__) && __GNUC__ >= 14 && !defined(__clang__) && !defined(CPP_PROPERTY_EXPLICIT_OWNER) && \
    !defined(__cpp_modules)
    // A module cannot export a class that depends on a closure type.
    // The name of a closure type contains the function that it belongs to. Only the defaulted assignments and
    // comparisons of the owner use the mark, which registers their names with friend injection. The property follows in
    // the same function.
#define CPP_PROPERTY_TELLS_CALLER_ 1
    template <typename Closure>
    consteval std::string_view closure_name()
    {
        return __PRETTY_FUNCTION__;
    }
    template <typename Closure>
    consteval std::uint64_t operator_id()
    {
        constexpr auto name = closure_name<Closure>();
        if (__builtin_strstr(name.data(), "operator=(") == nullptr &&
            __builtin_strstr(name.data(), "operator==(") == nullptr &&
            __builtin_strstr(name.data(), "operator<=>(") == nullptr)
            return 0;
        std::uint64_t hash = 14695981039346656037U;
        for (const char c : name) hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211U;
        return hash == 0 ? 1 : hash;
    }
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnon-template-friend"
#pragma GCC diagnostic ignored "-Wunused-function"
    template <typename Owner, std::uint64_t Id>
    struct operator_slot
    {
        friend auto registered_operator(operator_slot<Owner, Id>);
    };
#pragma GCC diagnostic pop
    template <typename Owner, std::uint64_t Id>
    struct operator_store
    {
        friend auto registered_operator(operator_slot<Owner, Id>) { return true; }
        static constexpr bool value = true;
    };
    template <typename Owner>
    struct operator_store<Owner, 0>
    {
        static constexpr bool value = false;
    };
    template <typename Owner, std::uint64_t Id>
    concept is_registered_operator = Id != 0 && requires { registered_operator(operator_slot<Owner, Id>{}); };
#define CPP_PROPERTY_REGISTER_CALLER_(Owner) \
    ::cpp_property::detail::operator_store<Owner, ::cpp_property::detail::operator_id<decltype([] {})>()>::value
#define CPP_PROPERTY_CALLED_BY_OWNER_(Owner) \
    ::cpp_property::detail::is_registered_operator<Owner, ::cpp_property::detail::operator_id<decltype([] {})>()>
#else
#define CPP_PROPERTY_TELLS_CALLER_ 0
#define CPP_PROPERTY_REGISTER_CALLER_(Owner) false
#define CPP_PROPERTY_CALLED_BY_OWNER_(Owner) false
#endif
    struct caller_probe
    {
        template <typename Owner>
        struct mark
        {
            constexpr mark() = default;
            constexpr mark(const mark&) = default;
            ~mark() = default;
            mark& operator=(const mark&) && = delete;
            template <std::same_as<mark> Mark, bool = CPP_PROPERTY_REGISTER_CALLER_(Owner)>
            constexpr mark& operator=(const Mark&)
            {
                return *this;
            }
            template <std::same_as<mark> Mark, bool = CPP_PROPERTY_REGISTER_CALLER_(Owner)>
            friend constexpr bool operator==(const mark&, const Mark&)
            {
                return true;
            }
        };
        template <typename Owner>
        struct member
        {
            int by_owner = 0;
            int by_user = 0;

            constexpr member() = default;
            constexpr member(const member&) = default;
            ~member() = default;
            member& operator=(const member&) && = delete;
            template <std::same_as<member> Member, bool ByOwner = CPP_PROPERTY_CALLED_BY_OWNER_(Owner)>
            constexpr member& operator=(const Member&)
            {
                ++(ByOwner ? by_owner : by_user);
                return *this;
            }
            template <std::same_as<member> Member, bool ByOwner = CPP_PROPERTY_CALLED_BY_OWNER_(Owner)>
            friend constexpr bool operator==(const member&, const Member&)
            {
                return ByOwner;
            }
        };
        struct compared
        {
            mark<compared> n;
            member<compared> m;

            [[nodiscard]] constexpr bool operator==(const compared&) const = default;
            [[nodiscard]] constexpr bool equals(const compared& other) const { return m == other.m; }
        };
        struct implicit
        {
            mark<implicit> n;
            member<implicit> m;

            constexpr void assign(const implicit& other) { m = other.m; }
        };
        // one of its assignments is defaulted, the other is not
        struct written
        {
            mark<written> n;
            member<written> m;

            constexpr written() = default;
            constexpr written(const written&) = default;
            ~written() = default;
            constexpr written& operator=(written&&) = default;
            constexpr written& operator=(const written& other)
            {
                m = other.m;
                return *this;
            }
        };
        [[nodiscard]] static constexpr bool run_comparison()
        {
            const compared a;
            const compared b;
            return !a.equals(b) && a == b && !(a.m == b.m) && !a.equals(b);
        }
        [[nodiscard]] static constexpr bool run()
        {
            implicit a;
            const implicit b;
            a.assign(b);
            a = b;
            a.m = b.m;
            a = implicit();
            a.assign(b);
            written c;
            const written d;
            c = d;
            c = written();
            c = d;
            return a.m.by_owner == 2 && a.m.by_user == 3 && c.m.by_owner == 1 && c.m.by_user == 2;
        }
    };
    inline constexpr bool caller_is_known = caller_probe::run();
    // GCC 16 with reflection evaluates the argument of a comparison in another function if a constraint uses it first.
    // This cannot be checked here, so the mark always announces the comparison.
    inline constexpr bool comparer_is_known = !CPP_PROPERTY_HAS_REFLECTION_ && caller_probe::run_comparison();

    // Has a trivial assignment. A derived class imports it, so that it is only selected if there is no better operator.
    template <typename Derived>
    struct trivially_assigned
    {
    };

    // The assignment of the owner also assigns the field of the property.
    template <typename Field, typename Mark>
    inline constexpr bool is_field_assignable =
        std::is_assignable_v<Field&,
                             std::conditional_t<std::is_const_v<std::remove_reference_t<Mark>>, const Field&,
                                                std::conditional_t<std::is_lvalue_reference_v<Mark>, Field&, Field>>>;

    template <typename Property>
    using result_t = decltype(std::declval<Property&>().operator()());
    template <typename Property>
    using value_t = std::remove_cvref_t<result_t<const Property>>;

    template <bool Condition>
    using enable = std::enable_if_t<Condition, int>;
    // delays a check until the template that it belongs to is used
    template <typename T, typename>
    struct dependent
    {
        using type = T;
    };
    template <typename T, typename Argument>
    using dependent_t = typename dependent<T, Argument>::type;
    template <typename T>
    inline constexpr bool is_mutable_lvalue =
        std::is_lvalue_reference_v<T> && !std::is_const_v<std::remove_reference_t<T>>;

    // The last template parameter and the constraint of an assignment. GCC evaluates a default argument before the
    // constraint, also if the function is not selected, so the constraint is a template parameter in front of it. It is
    // a nested requirement, so that its second part is not checked if the first one is false. Clang crashes for this
    // form.
#if CPP_PROPERTY_TELLS_CALLER_
#define CPP_PROPERTY_ACCESS_OF_(Argument) dependent_t<Access, Argument>
#define CPP_PROPERTY_BY_OWNER_IF_(...) \
    , enable<requires { requires __VA_ARGS__; }> = 0, bool ByOwner = CPP_PROPERTY_CALLED_BY_OWNER_(Owner) >
#else
#define CPP_PROPERTY_ACCESS_OF_(Argument) Access
#define CPP_PROPERTY_BY_OWNER_IF_(...) \
    , bool ByOwner = false >           \
                     requires __VA_ARGS__
#endif

    template <typename Owner, typename Access>
    class copy_mark;
    template <typename Owner, typename Access>
    class copy_mark<Owner*, Access> : trivially_assigned<copy_mark<Owner*, Access>>
    {
        friend Owner;

        // the type of the call of the getter, which has no const if it is a scalar

        using trivially_assigned<copy_mark>::operator=;
        // The registration comes first: it must also happen if this mark has no setter, because GCC 15 looks only once
        // whether the calling function is registered.
        template <
            typename Mark, bool = CPP_PROPERTY_REGISTER_CALLER_(Owner),
            enable<std::same_as<std::remove_cvref_t<Mark>, copy_mark> && has_any_setter<dependent_t<Access, Mark>> &&
                   is_field_assignable<typename Access::field_type, Mark>> = 0>
        CPP_PROPERTY_ALWAYS_INLINE_ copy_mark& operator=(Mark&&) noexcept
        {
            // `a.x = b.x` of an object that is not const is known to be written by a person
            static_assert(!is_mutable_lvalue<Mark>, "the assignment of a class with setters must take a const object");
            if constexpr (!caller_is_known &&
                          has_setter<Owner, Access,
                                     result_t<const std::remove_cvref_t<decltype(std::declval<Owner&>().*
                                                                                 Access::template member<Owner>())>>>)
            {
                Owner* const owner = owner_of<Owner>(this, Access::template mark<Owner>());
                announce_owner_assignment(__builtin_addressof(owner->*Access::template member<Owner>()));
            }
            return *this;
        }
        template <typename Mark>
        requires std::same_as<std::remove_cvref_t<Mark>, copy_mark> && has_any_setter<Access> &&
                     (!is_field_assignable<typename Access::field_type, Mark>)
        copy_mark& operator=(Mark&&) = delete;
        // Never viable for the member of an owner. It replaces the implicit operator, which would be the best match.
        copy_mark& operator=(const copy_mark&) const&& = delete;

    public:
        constexpr copy_mark() = default;
        constexpr copy_mark(const copy_mark&) = default;
        ~copy_mark() = default;
        // for the defaulted comparison of the owner
#if CPP_PROPERTY_TELLS_CALLER_
        template <std::same_as<copy_mark> Mark, bool = CPP_PROPERTY_REGISTER_CALLER_(Owner)>
        friend constexpr bool operator==(const copy_mark& left, const Mark&) noexcept
#else
        friend constexpr bool operator==(const copy_mark& left, const copy_mark&) noexcept
#endif
        {
            left.announce_comparison();
            return true;
        }
#if CPP_PROPERTY_TELLS_CALLER_
        template <std::same_as<copy_mark> Mark, bool = CPP_PROPERTY_REGISTER_CALLER_(Owner)>
        friend constexpr std::strong_ordering operator<=>(const copy_mark& left, const Mark&) noexcept
#else
        friend constexpr std::strong_ordering operator<=>(const copy_mark& left, const copy_mark&) noexcept
#endif
        {
            left.announce_comparison();
            return std::strong_ordering::equal;
        }

    private:
        constexpr void announce_comparison() const noexcept
        {
            // the property of prop_auto is a field
            if constexpr (!comparer_is_known && std::same_as<typename Access::field_type, no_field>)
            {
                const Owner* const owner = owner_of<Owner>(this, Access::template mark<Owner>());
                compared_with_owner =
                    assigned_property_of(__builtin_addressof(owner->*Access::template member<Owner>()));
            }
        }
    };

    template <typename T>
    inline constexpr bool is_expected_v = false;
#if defined(__cpp_lib_expected)
    template <typename T, typename E>
    inline constexpr bool is_expected_v<std::expected<T, E>> = true;
#endif

    // The type of the value is a member of Access. The last argument of the class templates only makes the functions in
    // the namespace of the value visible to argument-dependent lookup. std::expected must stay invisible, because the
    // constraints of its comparison operators in C++26 would depend on themselves.
    template <typename Access, typename Value = std::remove_cvref_t<typename Access::result_type>>
    using associated_t = std::conditional_t<is_expected_v<Value>, void, Value>;

    // The accessors of prop_auto.
    struct get_and_set
    {
    };
    struct get_only
    {
    };
    struct get_and_private_set
    {
    };
    struct get_reference
    {
    };
    // whether the getter of a non-const object returns a reference to a non-const value
    template <typename Access>
    concept returns_reference = std::same_as<typename Access::accessors, get_reference>;
    // Only these spellings are allowed, so that others can get a meaning in the future.
    consteval int parse_accessors(std::string_view text)
    {
        constexpr std::string_view spellings[] = {"get", "get&", "get &", "get, private set", "get,private set"};
        constexpr int kinds[] = {1, 2, 2, 3, 3};
        for (std::size_t i = 0; i < std::size(kinds); ++i)
        {
            if (text == spellings[i]) return kinds[i];
        }
        if (text == "get, set" || text == "set, get") return 4;
        if (text == "get, init") return 5;
        return 0;
    }
    template <int Kind>
    struct accessors_of
    {
        static_assert(Kind != 4, "for { get; set; } write prop_auto(name)");
        static_assert(Kind != 5, "for { get; init; } write prop_auto(name, get)");
        static_assert(Kind != 0,
                      "write prop_auto(name), prop_auto(name, get), prop_auto(name, get&) or "
                      "prop_auto(name, get, private set)");
        using type = get_and_set;
    };
    template <>
    struct accessors_of<1>
    {
        using type = get_only;
    };
    template <>
    struct accessors_of<2>
    {
        using type = get_reference;
    };
    template <>
    struct accessors_of<3>
    {
        using type = get_and_private_set;
    };

    // std::string converts to std::string_view, but a property needs a conversion of its own for it.
    struct no_string_view
    {
    };
    template <typename T>
    struct string_view_of
    {
        using type = no_string_view;
    };
    template <typename Char, typename Traits, typename Allocator>
    struct string_view_of<std::basic_string<Char, Traits, Allocator>>
    {
        using type = std::basic_string_view<Char, Traits>;
    };
    template <typename T>
    using string_view_of_t = typename string_view_of<std::remove_cvref_t<T>>::type;
    template <typename T>
    concept string_reference = std::is_lvalue_reference_v<T> && (!std::same_as<string_view_of_t<T>, no_string_view>);

    // Compares values, and arrays by their elements.
    template <typename T>
    constexpr bool equal_values(const T& left, const T& right)
    {
        if constexpr (std::is_array_v<T>)
        {
            for (std::size_t i = 0; i < std::extent_v<T>; ++i)
            {
                if (!equal_values(left[i], right[i])) return false;
            }
            return true;
        }
        else
        {
            return static_cast<bool>(left == right);
        }
    }
    template <typename T>
    concept is_equality_comparable = requires(const std::remove_all_extents_t<std::remove_cvref_t<T>>& v) {
        { v == v } -> std::convertible_to<bool>;
    };
    // The comparison of such a property would depend on itself in GCC 13.
    template <typename Owner, typename Property>
    concept returns_owner = std::same_as<Owner, value_t<Property>>;
    template <typename T>
    concept is_three_way_comparable =
        (!std::is_array_v<std::remove_cvref_t<T>>) && requires(const std::remove_cvref_t<T>& v) { v <=> v; };

    // The type of a getter. A getter without a type cannot have a setter, because the class is not complete at that
    // point.
    template <typename Getter>
    struct getter_result
    {
    };
    template <typename Owner, typename Result>
    struct getter_result<Result (Owner::*)() const>
    {
        static constexpr bool is_noexcept = false;
        using type = Result;
    };
    template <typename Owner, typename Result>
    struct getter_result<Result (Owner::*)() const noexcept>
    {
        static constexpr bool is_noexcept = true;
        using type = Result;
    };
    template <typename This, typename Owner>
    struct check_owner
    {
        static_assert(
            std::same_as<This, Owner*>,
            "this property belongs to another class: write prop_override_set to override its setter, prop_get and "
            "prop_set to declare a new property, or prop_owner(Class) if CPP_PROPERTY_EXPLICIT_OWNER is defined");
        using type = void;
    };
    struct any_argument
    {
        template <typename T>
        operator T() const;  // NOLINT
    };
    template <typename Setter>
    concept has_one_parameter = !std::is_invocable_v<Setter, any_argument, any_argument>;

    // The type of `value` in a setter.
    template <typename Owner, typename Access>
    struct setter_value
    {
        static_assert(has_named_type<Owner, Access>,
                      "a property with a setter needs a type: prop_get(name) -> type { ... }");
        using type = int;
    };
    template <typename Owner, typename Access>
    requires requires { typename Access::result_type; }
    struct setter_value<Owner, Access>
    {
        using type = std::remove_cvref_t<typename Access::result_type>;
    };
    template <typename Owner, typename Access>
    requires (!requires { typename Access::result_type; }) && requires { Access::template getter<Owner>(); }
    struct setter_value<Owner, Access>
    {
        using type = std::remove_cvref_t<typename getter_result<decltype(Access::template getter<Owner>())>::type>;
    };

    // whether `T value = {arguments};` is valid
    template <typename T>
    void initialize(T);
    template <typename T, typename... Args>
    concept brace_initializable = requires(Args&&... args) { initialize<T>({static_cast<Args&&>(args)...}); };
    struct in_braces
    {
    };

    struct stream_access;
    template <typename Owner, typename Access>
    class property;
    // The argument for the owner is a pointer, because such a property holds no value of its owner. Libraries that look
    // for recursive types in template arguments need this. The type of prop_get cannot name its value, which can be of
    // the type of the owner, so it has the owner itself.
    template <typename Owner, typename Access, typename Value>
    class auto_field;
    template <typename Owner, typename Access, typename Value>
    class auto_property;
    template <typename Owner, typename Access, typename Associated>
    class restricted_property;

    template <typename T>
    inline constexpr bool is_property_v = false;
    template <typename Owner, typename Access>
    inline constexpr bool is_property_v<property<Owner, Access>> = true;
    template <typename Owner, typename Access, typename Value>
    inline constexpr bool is_property_v<auto_field<Owner*, Access, Value>> = true;
    template <typename Owner, typename Access, typename Value>
    inline constexpr bool is_property_v<auto_property<Owner*, Access, Value>> = true;
    template <typename Owner, typename Access, typename Value>
    inline constexpr bool is_property_v<restricted_property<Owner*, Access, Value>> = true;

    template <typename T>
    concept property_type = is_property_v<std::remove_cvref_t<T>>;
    template <typename T>
    concept not_property_type = (!property_type<T>);
    // Numbers and enumerations are passed by value, because a reference cannot bind to a bit-field, and it needs the
    // definition of a static constant.
    template <typename T>
    concept scalar = std::is_arithmetic_v<std::remove_cvref_t<T>> || std::is_enum_v<std::remove_cvref_t<T>>;
    // The built-in operators are used for two numbers.
    template <typename P, typename U>
    concept both_numbers = std::is_arithmetic_v<std::remove_cvref_t<U>> && std::is_arithmetic_v<value_t<P>>;

    template <typename Other, typename Property>
    concept same_property = std::same_as<std::remove_cvref_t<Other>, Property>;

    // The element type of a std::initializer_list that can initialize T.
    template <typename T>
    struct list_element
    {
    };
    template <typename T>
    requires std::is_object_v<typename T::value_type>
    struct list_element<T>
    {
        using type = typename T::value_type;
    };

    // Types that have their own operator->, such as pointers, smart pointers and std::optional.
    template <typename T>
    concept arrow_type = std::is_pointer_v<T> || requires(const T& v) { v.operator->(); };

    // Types whose elements outlive them.
    template <typename T>
    concept borrowed = std::is_pointer_v<T> || std::ranges::enable_borrowed_range<T>;

    // Accesses an element of a returned object. The object dies at the end of the access, so the element is returned by
    // value unless it outlives the object. It is const if possible, so that a write to it is an error.
    template <typename Value, typename Access>
    constexpr decltype(auto) access_element(Value&& value, Access access)
    {
        using Object = std::remove_cv_t<Value>;
        using Result = decltype(access(value));
        using Element = std::remove_cvref_t<Result>;
        if constexpr (borrowed<Object>)
        {
            return access(value);
        }
        else if constexpr (std::is_lvalue_reference_v<Result>)
        {
            static_assert(!std::is_polymorphic_v<Element>,
                          "the getter returns the owner of the element by value; write *object.name() to access it");
            if constexpr (std::copy_constructible<Element>)
            {
                using Copy = std::conditional_t<std::is_class_v<Element>, const Element, Element>;
                return Copy(access(value));
            }
            else
            {
                static_assert(
                    !requires(const Object& v) { v.use_count(); },
                    "the element is shared and cannot be copied; write *object.name() to access it");
                return Element(static_cast<std::remove_reference_t<Result>&&>(access(value)));
            }
        }
        else if constexpr (requires(const Object& v) { access(v); })
        {
            using Constant = std::remove_cvref_t<decltype(access(std::as_const(value)))>;
            // proxies such as std::vector<bool>::reference refer to the object
            if constexpr (std::is_class_v<Constant> && requires { typename Object::value_type; })
            {
                if constexpr (std::convertible_to<Constant, typename Object::value_type>)
                    return static_cast<typename Object::value_type>(access(std::as_const(value)));
                else
                    return Constant(access(std::as_const(value)));
            }
            else
            {
                return Constant(access(std::as_const(value)));
            }
        }
        else
        {
            return access(value);
        }
    }

    // Keeps a returned object alive while operator-> accesses its member.
    template <typename Value>
    struct arrow_proxy
    {
        const Value value;
        [[nodiscard]] constexpr const Value* operator->() const noexcept { return __builtin_addressof(value); }
    };

    // Keeps a returned range alive for a range-based for, which calls the getter once. It cannot be moved, so it is not
    // an iterator for the algorithms, which would call begin() and end() of different ranges.
    template <typename Range>
    class owned_range_iterator
    {
        static constexpr bool is_const = requires(const Range& r) {
            std::begin(r);
            std::end(r);
        };
        std::conditional_t<is_const, const Range, Range> range_;
        decltype(std::begin(range_)) position_;
        decltype(std::end(range_)) end_;

    public:
        struct sentinel
        {
        };
        template <typename Getter>
        constexpr explicit owned_range_iterator(const Getter& getter)
            : range_(getter()), position_(std::begin(range_)), end_(std::end(range_))
        {
        }
        owned_range_iterator(const owned_range_iterator&) = delete;
        owned_range_iterator& operator=(const owned_range_iterator&) = delete;
        ~owned_range_iterator() = default;
        [[nodiscard]] constexpr decltype(auto) operator*() const { return *position_; }
        constexpr void operator++() { ++position_; }
        [[nodiscard]] constexpr bool operator==(sentinel) const { return position_ == end_; }
    };
    template <typename Property>
    concept returns_owned_range = (!std::is_reference_v<result_t<const Property>>) && (!borrowed<value_t<Property>>) &&
                                  requires(value_t<Property>& r) {
                                      std::begin(r);
                                      std::end(r);
                                  };

    // The value of std::optional<bool> must not be confused with has_value().
    template <typename T>
    concept wraps_bool = requires(const T& v) {
        requires std::same_as<typename T::value_type, bool>;
        v.has_value();
    };
    template <typename T>
    concept needs_explicit_bool =
        std::is_class_v<T> && !wraps_bool<T> && requires(const T& v) { static_cast<bool>(v); };

    struct increment_value
    {
        static constexpr bool is_unary = true;
        constexpr auto operator()(auto& value) const -> decltype(++value) { return ++value; }
    };
    struct decrement_value
    {
        static constexpr bool is_unary = true;
        constexpr auto operator()(auto& value) const -> decltype(--value) { return --value; }
    };

    // the operand, or the value of a property
    template <typename T>
    constexpr decltype(auto) value_of(const T& operand)
    {
        if constexpr (property_type<T>)
            return operand();
        else
            return (operand);
    }

    template <typename Access>
    concept can_give_away =
        returns_reference<Access> || (std::same_as<typename Access::accessors, get_and_set> && !has_any_setter<Access>);

    template <typename T, typename Value>
    concept casts_from =
        (!std::is_convertible_v<Value, T>) && (!std::same_as<T, bool>) &&
        (std::is_enum_v<T> || std::is_enum_v<Value>) && (std::is_enum_v<T> || std::is_arithmetic_v<T>) &&
        (std::is_enum_v<Value> || std::is_arithmetic_v<Value>);

    // A smart pointer to a base class or to a constant object, for example.
    template <typename Result, typename T>
    concept related_pointer = std::is_class_v<T> && (!std::same_as<T, std::remove_cvref_t<Result>>) && requires {
        typename T::element_type;
        typename std::remove_cvref_t<Result>::element_type;
    } && std::is_convertible_v<Result, T>;

    // The conversions that are templates. They are in one class, because those of a derived class would hide the
    // others.
    template <typename Derived, typename Access>
    struct conversions
    {
        // contextual conversion for values such as smart pointers and std::optional
        // It is a template because Clang ignores the constraint of a non-template conversion in a switch statement.
        template <std::same_as<bool> Bool>
        requires needs_explicit_bool<value_t<Derived>>
        constexpr explicit operator Bool() const
        {
            return static_cast<bool>(static_cast<const Derived&>(*this)());
        }

        // static_cast between an enumeration and a number, which has no implicit conversion. There is none to bool,
        // because `if (object.name)` would then work for a scoped enumeration.
        template <typename T>
        requires casts_from<T, value_t<Derived>>
        constexpr explicit operator T() const
        {
            return static_cast<T>(static_cast<const Derived&>(*this)());
        }
    };
    // GCC rejects a class with a template for an implicit conversion in a switch statement. Therefore, prop_auto has it
    // only if the value can be a smart pointer. The type of the value of prop_get is not known here.
    template <typename Derived, typename Access>
    requires requires { typename Access::field_type::element_type; } ||
             std::same_as<typename Access::field_type, no_field>
    struct conversions<Derived, Access>
    {
        template <std::same_as<bool> Bool>
        requires needs_explicit_bool<value_t<Derived>>
        constexpr explicit operator Bool() const
        {
            return static_cast<bool>(static_cast<const Derived&>(*this)());
        }

        template <typename T>
        requires casts_from<T, value_t<Derived>>
        constexpr explicit operator T() const
        {
            return static_cast<T>(static_cast<const Derived&>(*this)());
        }

        template <typename T>
        requires related_pointer<result_t<const Derived>, T>
        constexpr operator T() const  // NOLINT
        {
            return static_cast<const Derived&>(*this)();
        }
    };

    // Operators that are common to both kinds of properties. Each modifying operator exists twice: the private one is
    // selected if the setter is private, and only the owner can call it.
    template <typename Derived, typename Owner, typename Access>
    class property_operators : public conversions<Derived, Access>
    {
        friend Owner;

        [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ constexpr const Derived& derived() const noexcept
        {
            return static_cast<const Derived&>(*this);
        }
        [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ constexpr Derived& derived() noexcept
        {
            return static_cast<Derived&>(*this);
        }

        template <typename Value, bool Private>
        static constexpr bool writable =
            Derived::template accepts<Value> &&
            (Derived::is_restricted || has_private_setter<Owner, Access, Value>) == Private;

        // `change` modifies a value in place, and `binary` returns the new value of the operand that `evaluate`
        // returns, as `x = x + y` does. A type may have only the former. `current` is the value of the property if it
        // is already known, so that the getter is called only once.
        template <typename Change, typename Evaluate, typename Binary, typename... Current>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr void modify(Change change, Evaluate evaluate, Binary binary,
                                                          const Current&... current)
        {
            if constexpr (requires { change(*derived().direct_field()); })
                change(*derived().direct_field());
            else if constexpr (requires { change(*derived().owner_field()); })
                change(*derived().owner_field());
            else if constexpr (sizeof...(Current) != 0)
                write_changed(change, evaluate, binary, current...);
            else
                write_changed(change, evaluate, binary, std::as_const(derived())());
        }
        // The result of std::valarray or Eigen refers to its operands, so both exist until the setter returns.
        template <typename Change, typename Evaluate, typename Binary, typename Current>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr void write_changed(Change change, Evaluate evaluate, Binary binary,
                                                                 Current&& current)
        {
            using Value = std::remove_cvref_t<Current>;
            using Operand = decltype(evaluate());
            // ++ of a class can differ from + 1
            constexpr bool in_place = std::is_class_v<Value> && Derived::template accepts<Value> && requires(Value& v) {
                requires Change::is_unary;
                change(v);
            };
            if constexpr (!in_place && requires {
                              requires Derived::template accepts<decltype(binary(static_cast<Current&&>(current),
                                                                                 std::declval<Operand>()))>;
                          })
            {
                using Result =
                    std::remove_cvref_t<decltype(binary(static_cast<Current&&>(current), std::declval<Operand>()))>;
                auto&& operand = evaluate();
                // integral promotion must not cause a conversion warning, but a setter can have a wider parameter
                if constexpr (std::is_arithmetic_v<Result> && std::is_arithmetic_v<Value> &&
                              !holds_all_values<Owner, Access, Result>)
                    derived().write_result([&] {
                        return static_cast<Value>(
                            binary(static_cast<Current&&>(current), static_cast<Operand&&>(operand)));
                    });
                else
                    derived().write_result(
                        [&] { return binary(static_cast<Current&&>(current), static_cast<Operand&&>(operand)); });
            }
            else
            {
                derived().write_result([&] { return changed_copy<Value>(change, static_cast<Current&&>(current)); });
            }
        }
        // Clang only constructs the result in place if the function names its type.
        template <typename Value, typename Change, typename Current>
        static constexpr Value changed_copy(Change change, Current&& current)
        {
            Value copy = static_cast<Current&&>(current);
            change(copy);
            return copy;
        }
        template <typename... Current>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr void increment(const Current&... current)
        {
            modify(
                increment_value{}, [] { return 1; },
                [](auto&& v, int) -> decltype(static_cast<decltype(v)>(v) + 1) {
                    return static_cast<decltype(v)>(v) + 1;
                },
                current...);
        }
        template <typename... Current>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr void decrement(const Current&... current)
        {
            modify(
                decrement_value{}, [] { return 1; },
                [](auto&& v, int) -> decltype(static_cast<decltype(v)>(v) - 1) {
                    return static_cast<decltype(v)>(v) - 1;
                },
                current...);
        }
        template <typename Result, typename Step>
        constexpr Result postfix(Step step)
        {
            Result previous = std::as_const(derived())();
            step(previous);
            return previous;
        }

    protected:
        // The argument prevents a conversion from {}, which would make `property = {}` ambiguous.
        constexpr explicit property_operators(std::in_place_t) noexcept {}
        constexpr property_operators(const property_operators&) = default;
        ~property_operators() = default;
        constexpr property_operators& operator=(const property_operators&) = default;

    public:
        // The operators below access the content of the result of the getter. They can modify it only if the getter
        // returns a reference to an object that is not const.
        // member access: forwards to the operator-> of the value, or accesses the value itself
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr decltype(auto) operator->() const { return arrow(derived()); }
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr decltype(auto) operator->()
        requires returns_reference<Access>
        {
            return arrow(derived());
        }

        // indirection operator
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr decltype(auto) operator*() const
        requires requires(const Derived& d) { *d(); }
        {
            return element(derived(), [](auto& v) -> decltype(*v) { return *v; });
        }
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr decltype(auto) operator*()
        requires returns_reference<Access> && requires(Derived& d) { *d(); }
        {
            return element(derived(), [](auto& v) -> decltype(*v) { return *v; });
        }

        // subscript operator
        template <typename Index>
        requires requires(const Derived& d, Index&& i) { d()[static_cast<Index&&>(i)]; } &&
                 (std::is_reference_v<result_t<const Derived>> ||
                  requires(const value_t<Derived>& v, Index&& i) { v[static_cast<Index&&>(i)]; })
        constexpr decltype(auto) operator[](Index&& i) const
        {
            return element(derived(), [&i](auto& v) -> decltype(v[static_cast<Index&&>(i)]) {
                return v[static_cast<Index&&>(i)];
            });
        }
        template <typename Index>
        requires returns_reference<Access> && requires(Derived& d, Index&& i) { d()[static_cast<Index&&>(i)]; }
        constexpr decltype(auto) operator[](Index&& i)
        {
            return element(derived(), [&i](auto& v) -> decltype(v[static_cast<Index&&>(i)]) {
                return v[static_cast<Index&&>(i)];
            });
        }

        // range-based for: the range must outlive the two calls
        constexpr auto begin() const
        requires (std::is_reference_v<result_t<const Derived>> || borrowed<value_t<Derived>>) &&
                 requires(const Derived& d) { std::begin(d()); }
        {
            decltype(auto) range = derived()();
            return std::begin(range);
        }
        constexpr auto end() const
        requires (std::is_reference_v<result_t<const Derived>> || borrowed<value_t<Derived>>) &&
                 requires(const Derived& d) { std::end(d()); }
        {
            decltype(auto) range = derived()();
            return std::end(range);
        }
        constexpr auto begin() const
        requires returns_owned_range<Derived>
        {
            return owned_range_iterator<value_t<Derived>>(derived());
        }
        constexpr auto end() const
        requires returns_owned_range<Derived>
        {
            return typename owned_range_iterator<value_t<Derived>>::sentinel();
        }
        constexpr auto begin()
        requires returns_reference<Access> && requires(Derived& d) { std::begin(d()); }
        {
            return std::begin(derived()());
        }
        constexpr auto end()
        requires returns_reference<Access> && requires(Derived& d) { std::end(d()); }
        {
            return std::end(derived()());
        }

        // The members of std::optional and std::expected that read the value, because -> accesses the object inside.
        [[nodiscard]] constexpr decltype(auto) has_value() const
        requires requires(const Derived& d) { d().has_value(); }
        {
            return derived()().has_value();
        }
        [[nodiscard]] constexpr decltype(auto) value() const
        requires requires(const Derived& d) {
            d().has_value();
            d().value();
        }
        {
            using Value = decltype(derived()().value());
            if constexpr (std::is_reference_v<result_t<const Derived>>)
                return derived()().value();
            else
                return std::remove_cvref_t<Value>(derived()().value());
        }
        [[nodiscard]] constexpr decltype(auto) value()
        requires returns_reference<Access> && requires(Derived& d) {
            d().has_value();
            d().value();
        }
        {
            return derived()().value();
        }
        template <typename U>
        requires requires(const Derived& d, U&& u) {
            d().has_value();
            d().value_or(static_cast<U&&>(u));
        }
        [[nodiscard]] constexpr auto value_or(U&& other) const
        {
            return derived()().value_or(static_cast<U&&>(other));
        }

#define CPP_PROPERTY_INCREMENT_(is_private)                                                         \
    constexpr Derived& operator++()                                                                 \
    requires (!std::same_as<value_t<Derived>, bool>) &&                                             \
             (requires(const Derived& d) { requires writable<decltype(d() + 1), is_private>; } ||   \
              (writable<value_t<Derived>, is_private> && requires(value_t<Derived>& v) { ++v; }) || \
              (!is_private && requires(Derived& d) { ++*d.direct_field(); }) ||                     \
              (is_private && requires(Derived& d) { ++*d.owner_field(); }))                         \
    {                                                                                               \
        increment();                                                                                \
        return derived();                                                                           \
    }                                                                                               \
    constexpr Derived& operator--()                                                                 \
    requires (!std::same_as<value_t<Derived>, bool>) &&                                             \
             (requires(const Derived& d) { requires writable<decltype(d() - 1), is_private>; } ||   \
              (writable<value_t<Derived>, is_private> && requires(value_t<Derived>& v) { --v; }) || \
              (!is_private && requires(Derived& d) { --*d.direct_field(); }) ||                     \
              (is_private && requires(Derived& d) { --*d.owner_field(); }))                         \
    {                                                                                               \
        decrement();                                                                                \
        return derived();                                                                           \
    }                                                                                               \
    constexpr auto operator++(int)                                                                  \
    requires (!std::same_as<value_t<Derived>, bool>) &&                                             \
             (requires(const Derived& d) { requires writable<decltype(d() + 1), is_private>; } ||   \
              (writable<value_t<Derived>, is_private> && requires(value_t<Derived>& v) { ++v; }) || \
              (!is_private && requires(Derived& d) { ++*d.direct_field(); }) ||                     \
              (is_private && requires(Derived& d) { ++*d.owner_field(); }))                         \
    {                                                                                               \
        if constexpr (requires(Derived& d) { (*d.direct_field())++; })                              \
            return (*derived().direct_field())++;                                                   \
        else if constexpr (requires(Derived& d) { (*d.owner_field())++; })                          \
            return (*derived().owner_field())++;                                                    \
        else                                                                                        \
            return postfix<value_t<Derived>>([&](const auto& previous) { increment(previous); });   \
    }                                                                                               \
    constexpr auto operator--(int)                                                                  \
    requires (!std::same_as<value_t<Derived>, bool>) &&                                             \
             (requires(const Derived& d) { requires writable<decltype(d() - 1), is_private>; } ||   \
              (writable<value_t<Derived>, is_private> && requires(value_t<Derived>& v) { --v; }) || \
              (!is_private && requires(Derived& d) { --*d.direct_field(); }) ||                     \
              (is_private && requires(Derived& d) { --*d.owner_field(); }))                         \
    {                                                                                               \
        if constexpr (requires(Derived& d) { (*d.direct_field())--; })                              \
            return (*derived().direct_field())--;                                                   \
        else if constexpr (requires(Derived& d) { (*d.owner_field())--; })                          \
            return (*derived().owner_field())--;                                                    \
        else                                                                                        \
            return postfix<value_t<Derived>>([&](const auto& previous) { decrement(previous); });   \
    }
#define CPP_PROPERTY_COMPOUND_WITH_(op, is_private, condition, parameter, right)                                \
    template <typename U>                                                                                       \
    requires condition &&                                                                                       \
                 (requires(const Derived& d, parameter u) {                                                     \
                     requires writable<decltype(d() op right(u)), is_private>;                                  \
                 } ||                                                                                           \
                  (writable<value_t<Derived>, is_private> &&                                                    \
                   requires(value_t<Derived>& v, parameter u) { v op## = right(u); }) ||                        \
                  (!is_private && requires(Derived& d, parameter u) { *d.direct_field() op## = right(u); }) ||  \
                  (is_private && requires(Derived& d, parameter u) { *d.owner_field() op## = right(u); }))      \
    constexpr Derived& operator op## = (parameter u)                                                            \
    {                                                                                                           \
        modify([&u](auto& v) -> decltype(v op## = right(u)) { return v op## = right(u); },                      \
               [&u]() -> decltype(auto) { return right(u); },                                                   \
               [](auto&& v, auto&& w) -> decltype(static_cast<decltype(v)>(v) op static_cast<decltype(w)>(w)) { \
                   return static_cast<decltype(v)>(v) op static_cast<decltype(w)>(w);                           \
               });                                                                                              \
        return derived();                                                                                       \
    }
        // An object that is not needed any more is moved. The reference to a constant can bind to a bit-field.
#define CPP_PROPERTY_COMPOUND_(op, is_private)                            \
    CPP_PROPERTY_COMPOUND_WITH_(op, is_private, true, const U&, value_of) \
    CPP_PROPERTY_COMPOUND_WITH_(op, is_private, (std::is_class_v<U> && !property_type<U>), U&&, std::move)
#define CPP_PROPERTY_CONST_COMPOUND_(op)                          \
    template <typename U>                                         \
    this_property_is_read_only operator op## = (const U&) const = \
        CPP_PROPERTY_DELETE_("the property has no setter, or the object is const");
#define CPP_PROPERTY_MODIFIERS_(is_private) \
    CPP_PROPERTY_INCREMENT_(is_private)     \
    CPP_PROPERTY_COMPOUND_(*, is_private)   \
    CPP_PROPERTY_COMPOUND_(/, is_private)   \
    CPP_PROPERTY_COMPOUND_(%, is_private)   \
    CPP_PROPERTY_COMPOUND_(+, is_private)   \
    CPP_PROPERTY_COMPOUND_(-, is_private)   \
    CPP_PROPERTY_COMPOUND_(<<, is_private)  \
    CPP_PROPERTY_COMPOUND_(>>, is_private)  \
    CPP_PROPERTY_COMPOUND_(&, is_private)   \
    CPP_PROPERTY_COMPOUND_(|, is_private)   \
    CPP_PROPERTY_COMPOUND_(^, is_private)

        CPP_PROPERTY_MODIFIERS_(false)
        CPP_PROPERTY_CONST_COMPOUND_(+)
        CPP_PROPERTY_CONST_COMPOUND_(-)
        CPP_PROPERTY_CONST_COMPOUND_(*)
        CPP_PROPERTY_CONST_COMPOUND_(/)

    private:
        CPP_PROPERTY_MODIFIERS_(true)

#undef CPP_PROPERTY_MODIFIERS_
#undef CPP_PROPERTY_CONST_COMPOUND_
#undef CPP_PROPERTY_COMPOUND_
#undef CPP_PROPERTY_COMPOUND_WITH_
#undef CPP_PROPERTY_INCREMENT_

        template <typename Self>
        static constexpr decltype(auto) arrow(Self& self)
        {
            using Result = result_t<Self>;
            using Value = std::remove_cvref_t<Result>;
            if constexpr (std::is_pointer_v<Value> || (arrow_type<Value> && std::is_reference_v<Result>))
                return self();
            else if constexpr (arrow_type<Value>)
                return static_cast<const Value>(self());
            else if constexpr (std::is_lvalue_reference_v<Result>)
                return __builtin_addressof(self());
            else
                return arrow_proxy<Value>{self()};
        }
        template <typename Self, typename AccessElement>
        static constexpr decltype(auto) element(Self& self, AccessElement access)
        {
            if constexpr (std::is_reference_v<result_t<Self>>)
                return access(self());
            else
                return access_element(self(), access);
        }
    };

    template <typename P>
    constexpr auto three_way(const P& left, const P& right)
    {
        using Ordering = decltype(left() <=> right());
        if (!comparer_is_known && is_owner_comparison(__builtin_addressof(left)))
            return static_cast<Ordering>(Ordering::equivalent);
        decltype(auto) value = left();  // the left getter is called first
        return static_cast<Ordering>(value <=> right());
    }

    // The property of prop_get and prop_set. It has no data: the address of a property leads to its owner.
    template <typename Owner, typename Access>
    class property : public property_operators<property<Owner, Access>, Owner, Access>
    {
        using Operators = property_operators<property, Owner, Access>;
        friend Operators;
        friend Owner;

        static constexpr bool is_restricted = false;
        template <typename Value>
        static constexpr bool accepts = has_setter<Owner, Access, Value>;

        [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ Owner& owner() const noexcept
        {
            return *owner_of<Owner>(this, Access::template member<Owner>());
        }
        void direct_field() const = delete;
        [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ decltype(auto) converted() const
        {
            if constexpr (std::is_lvalue_reference_v<result_t<const property>>)
                return std::as_const(this->operator()());
            else
                return this->operator()();
        }
        template <typename Value>
        CPP_PROPERTY_ALWAYS_INLINE_ void write(Value&& value)
        {
            auto field = no_field{};
            if constexpr (takes_directly<Owner, Access, Value>)
                Access::set(owner(), static_cast<Value&&>(value), field);
            else
                Access::set(owner(), setter_value_t<Owner, Access>(static_cast<Value&&>(value)), field);
        }
        // The result of a function initializes the parameter of the setter without a move.
        template <typename Function>
        CPP_PROPERTY_ALWAYS_INLINE_ void write_result(Function function)
        {
            auto field = no_field{};
            if constexpr (takes_directly<Owner, Access, decltype(function())>)
                Access::set_result(owner(), function, field);
            else
                write(function());
        }

        // The copy of an owner copies its fields, so there is nothing to do for the property. The imported operator is
        // selected for a property without a setter and keeps the owner trivially copyable.
        explicit property(const property&) = default;           // not for `auto x = object.name;`
        using Operators::operator=;
        property& operator=(const property&) const&& = delete;  // see copy_mark

        // The setter does not take the value of the same property, so only the assignment of the owner can use this.
        template <same_property<property> Other CPP_PROPERTY_BY_OWNER_IF_(
            has_any_setter<CPP_PROPERTY_ACCESS_OF_(Other)> &&
            (!has_setter<Owner, Access, result_t<const std::remove_reference_t<Other>>>)) property&
                  operator=(Other&&) noexcept
        {
            static_assert(!caller_is_known || ByOwner, "this property has no setter for this value");
            return *this;
        }

        template <bool ByOwner, bool FromMutable, property_type Other>
        CPP_PROPERTY_ALWAYS_INLINE_ void assign(const Other& other)
        {
            if constexpr (std::same_as<Other, property> && !FromMutable)
            {
                if (caller_is_known ? ByOwner : is_owner_assignment(this)) return;
            }
            write(other());
        }

        template <typename Self = property, typename Value = value_t<Self>>
        requires (!property_type<Value>) && (!scalar<Value>) && has_private_setter<Owner, Access, Value>
        CPP_PROPERTY_ALWAYS_INLINE_ property& operator=(Value&& value)
        {
            write(static_cast<Value&&>(value));
            return *this;
        }
        template <typename Self = property, typename Value = value_t<Self>>
        requires scalar<Value> && has_private_setter<Owner, Access, Value>
        CPP_PROPERTY_ALWAYS_INLINE_ property& operator=(Value value)
        {
            write(value);
            return *this;
        }
        template <property_type Other CPP_PROPERTY_BY_OWNER_IF_(
            has_any_setter<CPP_PROPERTY_ACCESS_OF_(Other)>&& has_private_setter<
                Owner, Access, result_t<const std::remove_reference_t<Other>>>) CPP_PROPERTY_ALWAYS_INLINE_ property&
                  operator=(Other&& other)
        {
            assign<ByOwner, is_mutable_lvalue<Other>>(std::as_const(other));
            return *this;
        }

    public:
        // Clang checks whether the owner can have a defaulted comparison before it knows the type of the getter.
#if CPP_PROPERTY_TELLS_CALLER_
        template <std::same_as<property> Other, bool ByOwner = CPP_PROPERTY_CALLED_BY_OWNER_(Owner)>
        requires (!has_named_type<Owner, Access>) || is_equality_comparable<result_t<const Other>>
        friend constexpr bool operator==(const property& left, const Other& right)
        {
#else
        friend constexpr bool operator==(const property& left, const property& right)
        requires (!has_named_type<Owner, Access>) || returns_owner<Owner, property> ||
                 is_equality_comparable<result_t<const property>>
        {
            constexpr bool ByOwner = false;
#endif
            if constexpr (ByOwner && comparer_is_known)
            {
                return true;
            }
            else
            {
                if (!comparer_is_known && is_owner_comparison(__builtin_addressof(left))) return true;
                decltype(auto) value = left();  // the left getter is called first
                return equal_values(value, right());
            }
        }
#if CPP_PROPERTY_TELLS_CALLER_
        template <std::same_as<property> Other, bool ByOwner = CPP_PROPERTY_CALLED_BY_OWNER_(Owner)>
        requires is_three_way_comparable<result_t<const Other>>
        friend constexpr auto operator<=>(const property& left, const Other& right)
        {
            if constexpr (ByOwner && comparer_is_known)
                return decltype(left() <=> right())::equivalent;
            else
                return three_way(left, right);
        }
#else
        // The type of the result is not known until the class is complete, so this must be a template.
        template <std::same_as<property> Other>
        requires is_three_way_comparable<result_t<const Other>>
        friend constexpr auto operator<=>(const property& left, const Other& right)
        {
            return three_way(left, right);
        }
#endif

        constexpr property() noexcept : Operators(std::in_place) {}
        ~property() = default;
        template <std::same_as<property> Self>
        property(const Self&) = CPP_PROPERTY_DELETE_("write object.name() to get the value");
        property(property&) = CPP_PROPERTY_DELETE_("write object.name() to get the value");

        template <typename Self = Owner>
        [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ auto operator()() const
            -> decltype(Access::get(std::declval<const Self&>()))
        {
            static_assert(!std::is_void_v<decltype(Access::get(std::declval<const Self&>()))>,
                          "prop_get must return a value");
            return Access::get(std::as_const(owner()));
        }
        // `object.name(1)` could only call a function pointer. Write `object.name()(1)` for all callable values.
        template <typename... Args>
        requires (sizeof...(Args) != 0)
        write_two_parentheses_to_call_the_value operator()(Args&&...) const =
            CPP_PROPERTY_DELETE_("write object.name()(arguments) to call the value");

        // The type of the getter is not known until the class is complete, so it is deduced when the conversion is
        // needed. A template would be ambiguous or missing where the value needs another conversion, such as to a base
        // class.
        // `(*this)()` would need the type of this function to look for a conversion to a function pointer.
        // The result is constant, because an assignment through a reference would not call the setter.
        CPP_PROPERTY_ALWAYS_INLINE_ operator decltype(auto)() const { return converted(); }  // NOLINT
        CPP_PROPERTY_ALWAYS_INLINE_ operator decltype(auto)() { return converted(); }        // NOLINT
        template <typename Char, typename Traits>
        requires string_reference<result_t<const property>> &&
                 std::same_as<std::basic_string_view<Char, Traits>, string_view_of_t<value_t<property>>>
        operator std::basic_string_view<Char, Traits>() const  // NOLINT
        {
            return (*this)();
        }

        template <typename Self = property, typename Value = value_t<Self>>
        requires (!property_type<Value>) && (!scalar<Value>) && has_public_setter<Owner, Access, Value>
        CPP_PROPERTY_ALWAYS_INLINE_ property& operator=(Value&& value)
        {
            write(static_cast<Value&&>(value));
            return *this;
        }
        template <typename Self = property, typename Value = value_t<Self>>
        requires scalar<Value> && has_public_setter<Owner, Access, Value>
        CPP_PROPERTY_ALWAYS_INLINE_ property& operator=(Value value)
        {
            write(value);
            return *this;
        }
        template <property_type Other CPP_PROPERTY_BY_OWNER_IF_(
            has_any_setter<CPP_PROPERTY_ACCESS_OF_(Other)>&& has_public_setter<
                Owner, Access, result_t<const std::remove_reference_t<Other>>>) CPP_PROPERTY_ALWAYS_INLINE_ property&
                  operator=(Other&& other)
        {
            assign<ByOwner, is_mutable_lvalue<Other>>(std::as_const(other));
            return *this;
        }
        template <typename Value>
        requires (!property_type<Value>) && (!accepts<Value>)
        this_property_has_no_setter_for_this_value operator=(Value&&) =
            CPP_PROPERTY_DELETE_("this property has no setter for this value");
        template <not_property_type Value>
        the_object_is_const operator=(Value&&) const =
            CPP_PROPERTY_DELETE_("the object is const, so its properties are read-only");
        template <property_type Other>
        requires (!same_property<Other, property>) && (!accepts<result_t<const std::remove_reference_t<Other>>>)
        this_property_has_no_setter_for_this_value operator=(Other&&) =
            CPP_PROPERTY_DELETE_("this property has no setter for this value");
    };

    // The value of auto_property. The trivial assignment returns this class instead of auto_property, so it behaves
    // like it.
    template <typename Owner, typename Access, typename Associated>
    using property_of_field_t =
        std::conditional_t<std::same_as<typename Access::accessors, get_and_set>,
                           auto_property<Owner*, Access, Associated>, restricted_property<Owner*, Access, Associated>>;
    template <typename Owner, typename Access, typename Associated>
    class auto_field<Owner*, Access, Associated>
        : public property_operators<property_of_field_t<Owner, Access, Associated>, Owner, Access>
    {
        using ValueType = typename Access::field_type;
        static_assert(std::is_object_v<ValueType> && std::same_as<ValueType, std::remove_cv_t<ValueType>>,
                      "the type of prop_auto must be an object type without const or a reference");

    protected:
        ValueType value_;

        template <typename... Args>
        constexpr explicit auto_field(std::in_place_t, Args&&... args)
            : property_operators<property_of_field_t<Owner, Access, Associated>, Owner, Access>(std::in_place),
              value_(static_cast<Args&&>(args)...)
        {
        }
        template <typename... Args>
        constexpr explicit auto_field(in_braces, Args&&... args)
            : property_operators<property_of_field_t<Owner, Access, Associated>, Owner, Access>(std::in_place),
              value_{static_cast<Args&&>(args)...}
        {
        }
        constexpr auto_field(const auto_field&) = default;
        constexpr auto_field(auto_field&&) = default;
        ~auto_field() = default;

    public:
        constexpr auto_field& operator=(const auto_field&) = default;
        constexpr auto_field& operator=(auto_field&&) = default;

        [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ constexpr const ValueType& operator()() const& noexcept
        {
            return value_;
        }
        [[nodiscard]] CPP_PROPERTY_ALWAYS_INLINE_ constexpr ValueType& operator()() & noexcept
        requires returns_reference<Access>
        {
            return value_;
        }
        // `object.name(1)` could only call a function pointer. Write `object.name()(1)` for all callable values.
        template <typename... Args>
        requires (sizeof...(Args) != 0)
        write_two_parentheses_to_call_the_value operator()(Args&&...) const =
            CPP_PROPERTY_DELETE_("write object.name()(arguments) to call the value");
        // A reference to the value of a temporary object would dangle. The value is moved only if everybody can write
        // it, because std::move(object).name() would otherwise change it without the setter.
        [[nodiscard]] constexpr ValueType operator()() && noexcept(std::is_nothrow_move_constructible_v<ValueType>)
        requires std::move_constructible<ValueType> && can_give_away<Access>
        {
            return std::move(value_);
        }
        [[nodiscard]] constexpr ValueType operator()() const&& noexcept(std::is_nothrow_copy_constructible_v<ValueType>)
        requires std::is_copy_constructible_v<ValueType>
        {
            return value_;
        }
        store_the_object_in_a_variable operator()() const&&
        requires (!std::is_copy_constructible_v<ValueType>)
        = CPP_PROPERTY_DELETE_(
            "the value cannot be copied out of a temporary object, so store the object in a variable");
        // There is no conversion to ValueType&, because `object.name += 1` would then work without a setter.
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr operator const ValueType&() const noexcept { return value_; }  // NOLINT
        constexpr operator string_view_of_t<ValueType>() const noexcept                                      // NOLINT
        requires string_reference<const ValueType&>
        {
            return value_;
        }

#if defined(__cpp_lib_expected)
        // std::expected<T, E> compares with any type that compares with T. These are preferred to its templates.
        friend constexpr bool operator==(const auto_field& left, const ValueType& right)
        requires is_expected_v<ValueType>
        {
            return left() == right;
        }
        friend constexpr bool operator==(const ValueType& left, const auto_field& right)
        requires is_expected_v<ValueType>
        {
            return left == right();
        }
#endif
    };

    // The property of prop_auto. It holds its value, which is the `field` of its setter.
    template <typename Owner, typename Access, typename Associated>
    class auto_property<Owner*, Access, Associated> : public auto_field<Owner*, Access, Associated>
    {
        using ValueType = typename Access::field_type;

        using Operators = property_operators<auto_property, Owner, Access>;
        using Field = auto_field<Owner*, Access, Associated>;
        friend Operators;
        friend stream_access;
        friend Owner;

        using Field::value_;

        static constexpr bool is_restricted = false;
        template <typename Value>
        static constexpr bool accepts =
            has_setter<Owner, Access, Value> || (!has_any_setter<Access> && takes_value<ValueType, Value>);

        // without a setter, operators such as += modify the value in place
        [[nodiscard]] constexpr ValueType* direct_field() noexcept
        requires (!has_any_setter<Access>)
        {
            return __builtin_addressof(value_);
        }
        template <typename Value>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr void write(Value&& value)
        {
            if constexpr (takes_directly<Owner, Access, Value>)
                Access::set(*owner_of<Owner>(this, Access::template member<Owner>()), static_cast<Value&&>(value),
                            value_);
            else if constexpr (has_any_setter<Access>)
                Access::set(*owner_of<Owner>(this, Access::template member<Owner>()),
                            ValueType(static_cast<Value&&>(value)), value_);
            else
                value_ = static_cast<Value&&>(value);
        }
        template <typename Function>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr void write_result(Function function)
        {
            if constexpr (takes_directly<Owner, Access, decltype(function())>)
                Access::set_result(*owner_of<Owner>(this, Access::template member<Owner>()), function, value_);
            else
                write(function());
        }

        // The copy of an owner copies the value without the setter.
        explicit auto_property(const auto_property&) = default;           // not for `auto x = object.name;`
        explicit auto_property(auto_property&&) = default;
        auto_property& operator=(const auto_property&) const&& = delete;  // see copy_mark

        template <bool ByOwner, typename Other>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr void assign(Other&& other)
        {
            if constexpr (same_property<Other, auto_property> && is_field_assignable<ValueType, Other> &&
                          !is_mutable_lvalue<Other>)
            {
                if (caller_is_known ? ByOwner : is_owner_assignment(this))
                {
                    value_ = static_cast<Other&&>(other).value_;
                    return;
                }
            }
            write(std::as_const(other)());
        }
        // Only the assignment of the owner can assign a property whose setter does not take the value of another one.
        template <same_property<auto_property> Other CPP_PROPERTY_BY_OWNER_IF_(
            has_any_setter<CPP_PROPERTY_ACCESS_OF_(Other)> &&
            (!has_setter<Owner, CPP_PROPERTY_ACCESS_OF_(Other), const ValueType&>) &&
            is_field_assignable<ValueType, Other>) auto_property&
                  operator=(Other&& other) noexcept(
                      std::is_nothrow_assignable_v<ValueType&, decltype((std::declval<Other>().value_))>)
        {
            static_assert(!caller_is_known || ByOwner, "this property has no setter for this value");
            value_ = static_cast<Other&&>(other).value_;
            return *this;
        }

        template <typename Value = ValueType>
        requires (!property_type<Value>) && (!scalar<Value>) && has_private_setter<Owner, Access, Value>
        CPP_PROPERTY_ALWAYS_INLINE_ auto_property& operator=(Value&& value)
        {
            write(static_cast<Value&&>(value));
            return *this;
        }
        template <typename Value = ValueType>
        requires scalar<Value> && has_private_setter<Owner, Access, Value>
        CPP_PROPERTY_ALWAYS_INLINE_ auto_property& operator=(Value value)
        {
            write(value);
            return *this;
        }
        template <property_type Other CPP_PROPERTY_BY_OWNER_IF_(
            has_private_setter<Owner, Access, result_t<const std::remove_reference_t<Other>>>)
                      CPP_PROPERTY_ALWAYS_INLINE_ auto_property&
                      operator=(Other&& other)
        {
            assign<ByOwner>(static_cast<Other&&>(other));
            return *this;
        }

    public:
        using Field::operator=;  // selected for a property without a setter, keeps the owner trivially copyable
        constexpr auto_property() noexcept(std::is_nothrow_default_constructible_v<ValueType>) : Field(std::in_place) {}
        // The conversions of the class itself are preferred to a constructor of the value that takes any argument.
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr operator const ValueType&() const& noexcept
        {
            return this->value_;
        }  // NOLINT
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr operator const ValueType&() & noexcept { return this->value_; }  // NOLINT
        ~auto_property() = default;
        template <std::same_as<auto_property> Self>
        auto_property(const Self&) = CPP_PROPERTY_DELETE_("write object.name() to get the value");
        auto_property(auto_property&) = CPP_PROPERTY_DELETE_("write object.name() to get the value");

        // The initial value does not pass the setter.
        template <typename Value = ValueType>
        requires std::constructible_from<Value, std::initializer_list<typename list_element<Value>::type>>
        constexpr auto_property(std::initializer_list<typename list_element<Value>::type> values)
            : Field(std::in_place, values)  // NOLINT
        {
        }
        template <typename First, typename Second, typename... Rest>
        requires brace_initializable<ValueType, First, Second, Rest...>
        constexpr auto_property(First&& first, Second&& second, Rest&&... rest)  // NOLINT
            : Field(in_braces{}, static_cast<First&&>(first), static_cast<Second&&>(second),
                    static_cast<Rest&&>(rest)...)
        {
        }
        template <typename Value = ValueType>
        requires (!property_type<Value>) && std::convertible_to<Value, ValueType>
        constexpr auto_property(Value&& value) noexcept(std::is_nothrow_constructible_v<ValueType, Value>)
            : Field(std::in_place, static_cast<Value&&>(value))  // NOLINT
        {
        }
        template <property_type Other>
        requires (!std::same_as<std::remove_cvref_t<Other>, auto_property>) &&
                 std::convertible_to<result_t<const std::remove_reference_t<Other>>, ValueType>
        constexpr auto_property(Other&& other) : Field(std::in_place, std::as_const(other)())  // NOLINT
        {
        }

        template <typename Value = ValueType>
        requires (!property_type<Value>) && (!scalar<Value>) && accepts<Value> &&
                 (!has_private_setter<Owner, Access, Value>)
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr auto_property& operator=(Value&& value)
        {
            write(static_cast<Value&&>(value));
            return *this;
        }
        template <typename Value = ValueType>
        requires scalar<Value> && accepts<Value> && (!has_private_setter<Owner, Access, Value>)
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr auto_property& operator=(Value value)
        {
            write(value);
            return *this;
        }
        template <property_type Other CPP_PROPERTY_BY_OWNER_IF_(
            (!same_property<Other, auto_property> || has_any_setter<CPP_PROPERTY_ACCESS_OF_(Other)>) &&
            accepts<result_t<const std::remove_reference_t<Other>>> &&
            (!has_private_setter<Owner, Access, result_t<const std::remove_reference_t<Other>>>))
                      CPP_PROPERTY_ALWAYS_INLINE_ constexpr auto_property&
                      operator=(Other&& other)
        {
            assign<ByOwner>(static_cast<Other&&>(other));
            return *this;
        }
        template <typename Value>
        requires (!property_type<Value>) && (!accepts<Value>)
        this_property_has_no_setter_for_this_value operator=(Value&&) =
            CPP_PROPERTY_DELETE_("this property has no setter for this value");
        template <not_property_type Value>
        the_object_is_const operator=(Value&&) const =
            CPP_PROPERTY_DELETE_("the object is const, so its properties are read-only");

#if defined(__cpp_lib_expected)
        // std::expected<T, E> compares with any type that compares with T. These are preferred to its templates.
        friend constexpr bool operator==(const auto_property& left, const ValueType& right)
        requires is_expected_v<ValueType>
        {
            return left() == right;
        }
        friend constexpr bool operator==(const ValueType& left, const auto_property& right)
        requires is_expected_v<ValueType>
        {
            return left == right();
        }
#endif
    };
    // The property of prop_auto(name, get) and prop_auto(name, get, private set). Nobody or only the owner can modify
    // it. It has no setter, so the assignment of the owner is trivial.
    template <typename Owner, typename Access, typename Associated>
    class restricted_property<Owner*, Access, Associated> : public auto_field<Owner*, Access, Associated>
    {
        using ValueType = typename Access::field_type;
        using Operators = property_operators<restricted_property, Owner, Access>;
        using Field = auto_field<Owner*, Access, Associated>;
        friend Operators;
        friend Owner;

        using Field::value_;

        static constexpr bool is_restricted = true;
        template <typename Value>
        static constexpr bool accepts =
            std::same_as<typename Access::accessors, get_and_private_set> && takes_value<ValueType, Value>;

        void direct_field() const = delete;
        [[nodiscard]] constexpr ValueType* owner_field() noexcept
        requires std::same_as<typename Access::accessors, get_and_private_set>
        {
            return __builtin_addressof(value_);
        }
        template <typename Value>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr void write(Value&& value)
        {
            value_ = static_cast<Value&&>(value);
        }
        template <typename Function>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr void write_result(Function function)
        {
            value_ = function();
        }

        explicit restricted_property(const restricted_property&) = default;  // not for `auto x = object.name;`
        explicit restricted_property(restricted_property&&) = default;
        using Field::operator=;
        restricted_property& operator=(const restricted_property&) const&& = delete;  // see copy_mark

        template <typename Value = ValueType>
        requires (!property_type<Value>) && (!scalar<Value>) && accepts<Value>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr restricted_property& operator=(Value&& value)
        {
            write(static_cast<Value&&>(value));
            return *this;
        }
        template <typename Value = ValueType>
        requires scalar<Value> && accepts<Value>
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr restricted_property& operator=(Value value)
        {
            write(value);
            return *this;
        }
        template <property_type Other>
        requires (!same_property<Other, restricted_property>) && accepts<result_t<const std::remove_reference_t<Other>>>
        constexpr restricted_property& operator=(Other&& other)
        {
            write(std::as_const(other)());
            return *this;
        }

    public:
        constexpr restricted_property() noexcept(std::is_nothrow_default_constructible_v<ValueType>)
            : Field(std::in_place)
        {
        }
        // The conversions of the class itself are preferred to a constructor of the value that takes any argument.
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr operator const ValueType&() const& noexcept
        {
            return this->value_;
        }  // NOLINT
        CPP_PROPERTY_ALWAYS_INLINE_ constexpr operator const ValueType&() & noexcept { return this->value_; }  // NOLINT
        ~restricted_property() = default;
        template <std::same_as<restricted_property> Self>
        restricted_property(const Self&) = CPP_PROPERTY_DELETE_("write object.name() to get the value");
        restricted_property(restricted_property&) = CPP_PROPERTY_DELETE_("write object.name() to get the value");
        template <typename Value = ValueType>
        requires std::constructible_from<Value, std::initializer_list<typename list_element<Value>::type>>
        constexpr restricted_property(std::initializer_list<typename list_element<Value>::type> values)
            : Field(std::in_place, values)  // NOLINT
        {
        }
        template <typename First, typename Second, typename... Rest>
        requires brace_initializable<ValueType, First, Second, Rest...>
        constexpr restricted_property(First&& first, Second&& second, Rest&&... rest)  // NOLINT
            : Field(in_braces{}, static_cast<First&&>(first), static_cast<Second&&>(second),
                    static_cast<Rest&&>(rest)...)
        {
        }
        template <typename Value = ValueType>
        requires (!property_type<Value>) && std::convertible_to<Value, ValueType>
        constexpr restricted_property(Value&& value) noexcept(std::is_nothrow_constructible_v<ValueType, Value>)
            : Field(std::in_place, static_cast<Value&&>(value))  // NOLINT
        {
        }
        template <property_type Other>
        requires (!std::same_as<std::remove_cvref_t<Other>, restricted_property>) &&
                 std::convertible_to<result_t<const std::remove_reference_t<Other>>, ValueType>
        constexpr restricted_property(Other&& other) : Field(std::in_place, std::as_const(other)())  // NOLINT
        {
        }
        template <typename Value>
        requires (!property_type<Value>) && (!accepts<Value>)
        this_property_has_no_setter_for_this_value operator=(Value&&) =
            CPP_PROPERTY_DELETE_("this property has no setter for this value");
        template <not_property_type Value>
        the_object_is_const operator=(Value&&) const =
            CPP_PROPERTY_DELETE_("the object is const, so its properties are read-only");

#if defined(__cpp_lib_expected)
        // std::expected<T, E> compares with any type that compares with T. These are preferred to its templates.
        friend constexpr bool operator==(const restricted_property& left, const ValueType& right)
        requires is_expected_v<ValueType>
        {
            return left() == right;
        }
        friend constexpr bool operator==(const ValueType& left, const restricted_property& right)
        requires is_expected_v<ValueType>
        {
            return left == right();
        }
#endif
    };
    // Reads a value from a stream and passes it to the setter.
    template <typename T>
    concept stream_type = requires(T& stream) {
        stream.rdstate();
        stream.rdbuf();
    };
    struct stream_access
    {
        template <typename P>
        static constexpr bool is_direct = requires(P& property) { *property.direct_field(); };
        template <typename P>
        static auto& field(P& property)
        {
            return *property.direct_field();
        }
    };
    template <stream_type Stream, property_type P>
    requires requires(Stream& stream, value_t<P>& value, P& property) {
        stream >> value;
        property = std::move(value);
    } && (std::default_initializable<value_t<P>> || std::copy_constructible<value_t<P>>)
    Stream& operator>>(Stream& stream, P& property)
    {
        const auto read = [&](value_t<P> value) {
            if (stream >> value) property = std::move(value);
        };
        if constexpr (stream_access::is_direct<P>)
            stream >> stream_access::field(property);
        else if constexpr (std::default_initializable<value_t<P>>)
            read(value_t<P>());
        else
            read(value_t<P>(property()));
        return stream;
    }

    template <typename T>
    inline constexpr bool is_known_wrapper_v = is_expected_v<T>;
    template <typename T>
    inline constexpr bool is_known_wrapper_v<std::optional<T>> = true;

    // A wrapper like std::optional<T> compares with any type that compares with T. Reject the comparison between T
    // and a property of an unknown wrapper, otherwise the wrapper would compare its T with the property.
    template <typename Property, typename Operand>
    concept comparable_operand =
        // see the operators for std::expected
        !(is_expected_v<value_t<Property>> && is_expected_v<std::remove_cvref_t<Operand>>) &&
        (is_known_wrapper_v<value_t<Property>> || std::same_as<std::remove_cvref_t<Operand>, value_t<Property>> ||
         !requires(const value_t<Property>& v) {
             v.has_value();
             typename value_t<Property>::value_type;
         });

#pragma region operators
    template <property_type P>
    requires requires(const P& p) { ~p(); }
    constexpr decltype(auto) operator~(const P& p)
    {
        return ~p();
    }
    template <property_type P>
    requires requires(const P& p) { !p(); }
    constexpr decltype(auto) operator!(const P& p)
    {
        return !p();
    }
    template <property_type P>
    requires requires(const P& p) { -p(); }
    constexpr decltype(auto) operator-(const P& p)
    {
        return -p();
    }
    template <property_type P>
    requires requires(const P& p) { +p(); }
    constexpr decltype(auto) operator+(const P& p)
    {
        return +p();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() * static_cast<U&&>(u); }
    constexpr decltype(auto) operator*(const P& left, U&& right)
    {
        return left() * static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) * p(); }
    constexpr decltype(auto) operator*(U&& left, const P& right)
    {
        return static_cast<U&&>(left) * right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() * q(); }
    constexpr decltype(auto) operator*(const P& left, const Q& right)
    {
        return left() * right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() / static_cast<U&&>(u); }
    constexpr decltype(auto) operator/(const P& left, U&& right)
    {
        return left() / static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) / p(); }
    constexpr decltype(auto) operator/(U&& left, const P& right)
    {
        return static_cast<U&&>(left) / right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() / q(); }
    constexpr decltype(auto) operator/(const P& left, const Q& right)
    {
        return left() / right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() % static_cast<U&&>(u); }
    constexpr decltype(auto) operator%(const P& left, U&& right)
    {
        return left() % static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) % p(); }
    constexpr decltype(auto) operator%(U&& left, const P& right)
    {
        return static_cast<U&&>(left) % right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() % q(); }
    constexpr decltype(auto) operator%(const P& left, const Q& right)
    {
        return left() % right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() + static_cast<U&&>(u); }
    constexpr decltype(auto) operator+(const P& left, U&& right)
    {
        return left() + static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) + p(); }
    constexpr decltype(auto) operator+(U&& left, const P& right)
    {
        return static_cast<U&&>(left) + right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() + q(); }
    constexpr decltype(auto) operator+(const P& left, const Q& right)
    {
        return left() + right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() - static_cast<U&&>(u); }
    constexpr decltype(auto) operator-(const P& left, U&& right)
    {
        return left() - static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) - p(); }
    constexpr decltype(auto) operator-(U&& left, const P& right)
    {
        return static_cast<U&&>(left) - right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() - q(); }
    constexpr decltype(auto) operator-(const P& left, const Q& right)
    {
        return left() - right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() << static_cast<U&&>(u); }
    constexpr decltype(auto) operator<<(const P& left, U&& right)
    {
        return left() << static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) << p(); }
    constexpr decltype(auto) operator<<(U&& left, const P& right)
    {
        return static_cast<U&&>(left) << right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() << q(); }
    constexpr decltype(auto) operator<<(const P& left, const Q& right)
    {
        return left() << right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() >> static_cast<U&&>(u); }
    constexpr decltype(auto) operator>>(const P& left, U&& right)
    {
        return left() >> static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) >> p(); } && (!stream_type<U>)
    constexpr decltype(auto) operator>>(U&& left, const P& right)
    {
        return static_cast<U&&>(left) >> right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() >> q(); }
    constexpr decltype(auto) operator>>(const P& left, const Q& right)
    {
        return left() >> right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() & static_cast<U&&>(u); }
    constexpr decltype(auto) operator&(const P& left, U&& right)
    {
        return left() & static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) & p(); }
    constexpr decltype(auto) operator&(U&& left, const P& right)
    {
        return static_cast<U&&>(left) & right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() & q(); }
    constexpr decltype(auto) operator&(const P& left, const Q& right)
    {
        return left() & right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() ^ static_cast<U&&>(u); }
    constexpr decltype(auto) operator^(const P& left, U&& right)
    {
        return left() ^ static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) ^ p(); }
    constexpr decltype(auto) operator^(U&& left, const P& right)
    {
        return static_cast<U&&>(left) ^ right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() ^ q(); }
    constexpr decltype(auto) operator^(const P& left, const Q& right)
    {
        return left() ^ right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() | static_cast<U&&>(u); }
    constexpr decltype(auto) operator|(const P& left, U&& right)
    {
        return left() | static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) | p(); }
    constexpr decltype(auto) operator|(U&& left, const P& right)
    {
        return static_cast<U&&>(left) | right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() | q(); }
    constexpr decltype(auto) operator|(const P& left, const Q& right)
    {
        return left() | right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() == static_cast<U&&>(u); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator==(const P& left, U&& right)
    {
        return left() == static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) == p(); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator==(U&& left, const P& right)
    {
        return static_cast<U&&>(left) == right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() == q(); } && (!std::is_array_v<value_t<P>>)
    constexpr decltype(auto) operator==(const P& left, const Q& right)
    {
        return left() == right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() != static_cast<U&&>(u); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator!=(const P& left, U&& right)
    {
        return left() != static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) != p(); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator!=(U&& left, const P& right)
    {
        return static_cast<U&&>(left) != right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() != q(); } && (!std::is_array_v<value_t<P>>)
    constexpr decltype(auto) operator!=(const P& left, const Q& right)
    {
        return left() != right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() < static_cast<U&&>(u); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator<(const P& left, U&& right)
    {
        return left() < static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) < p(); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator<(U&& left, const P& right)
    {
        return static_cast<U&&>(left) < right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() < q(); }
    constexpr decltype(auto) operator<(const P& left, const Q& right)
    {
        return left() < right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() > static_cast<U&&>(u); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator>(const P& left, U&& right)
    {
        return left() > static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) > p(); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator>(U&& left, const P& right)
    {
        return static_cast<U&&>(left) > right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() > q(); }
    constexpr decltype(auto) operator>(const P& left, const Q& right)
    {
        return left() > right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() <= static_cast<U&&>(u); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator<=(const P& left, U&& right)
    {
        return left() <= static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) <= p(); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator<=(U&& left, const P& right)
    {
        return static_cast<U&&>(left) <= right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() <= q(); }
    constexpr decltype(auto) operator<=(const P& left, const Q& right)
    {
        return left() <= right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() >= static_cast<U&&>(u); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator>=(const P& left, U&& right)
    {
        return left() >= static_cast<U&&>(right);
    }
    template <not_property_type U, property_type P>
    requires (!both_numbers<P, U>) && requires(U&& u, const P& p) { static_cast<U&&>(u) >= p(); } &&
             comparable_operand<P, U>
    constexpr decltype(auto) operator>=(U&& left, const P& right)
    {
        return static_cast<U&&>(left) >= right();
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() >= q(); }
    constexpr decltype(auto) operator>=(const P& left, const Q& right)
    {
        return left() >= right();
    }
    template <property_type P, not_property_type U>
    requires (!both_numbers<P, U>) && requires(const P& p, U&& u) { p() <=> static_cast<U&&>(u); } &&
             comparable_operand<P, U>
    constexpr auto operator<=>(const P& left, U&& right)
    {
        return left() <=> static_cast<U&&>(right);
    }
    template <property_type P, property_type Q>
    requires requires(const P& p, const Q& q) { p() <=> q(); }
    constexpr auto operator<=>(const P& left, const Q& right)
    {
        return left() <=> right();
    }

    // Compares arrays by their elements for the defaulted comparison of the owner.
    template <typename T, std::size_t N>
    constexpr bool equal_arrays(const T (&left)[N], const T (&right)[N])  // NOLINT
    {
        for (std::size_t i = 0; i < N; ++i)
        {
            if constexpr (std::is_array_v<T>)
            {
                if (!equal_arrays(left[i], right[i])) return false;
            }
            else
            {
                if (!(left[i] == right[i])) return false;
            }
        }
        return true;
    }
    template <property_type P, property_type Q>
    requires std::is_array_v<value_t<P>> && std::same_as<value_t<P>, value_t<Q>> &&
             std::equality_comparable<std::remove_all_extents_t<value_t<P>>>
    constexpr bool operator==(const P& left, const Q& right)
    {
        return equal_arrays(left(), right());
    }
    // otherwise, the arrays would be compared by their addresses
    template <property_type P, property_type Q>
    requires std::is_array_v<value_t<P>> && std::same_as<value_t<P>, value_t<Q>> &&
                 (!std::equality_comparable<std::remove_all_extents_t<value_t<P>>>)
    constexpr bool operator==(const P& left, const Q& right) = delete;

    // std::optional<T> compares with any type that compares with T. These overloads are more specialized, so that a
    // property is compared by its value.
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { o == p(); }
    constexpr bool operator==(const std::optional<T>& left, const property<Owner, Access>& right)
    {
        return left == right();
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { p() == o; }
    constexpr bool operator==(const property<Owner, Access>& left, const std::optional<T>& right)
    {
        return left() == right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { o == p(); }
    constexpr bool operator==(const std::optional<T>& left, const auto_field<Owner*, Access, Value>& right)
    {
        return left == right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { p() == o; }
    constexpr bool operator==(const auto_field<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() == right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { o == p(); }
    constexpr bool operator==(const std::optional<T>& left, const auto_property<Owner*, Access, Value>& right)
    {
        return left == right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { p() == o; }
    constexpr bool operator==(const auto_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() == right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { o == p(); }
    constexpr bool operator==(const std::optional<T>& left, const restricted_property<Owner*, Access, Value>& right)
    {
        return left == right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { p() == o; }
    constexpr bool operator==(const restricted_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() == right;
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { o != p(); }
    constexpr bool operator!=(const std::optional<T>& left, const property<Owner, Access>& right)
    {
        return left != right();
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { p() != o; }
    constexpr bool operator!=(const property<Owner, Access>& left, const std::optional<T>& right)
    {
        return left() != right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { o != p(); }
    constexpr bool operator!=(const std::optional<T>& left, const auto_field<Owner*, Access, Value>& right)
    {
        return left != right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { p() != o; }
    constexpr bool operator!=(const auto_field<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() != right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { o != p(); }
    constexpr bool operator!=(const std::optional<T>& left, const auto_property<Owner*, Access, Value>& right)
    {
        return left != right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { p() != o; }
    constexpr bool operator!=(const auto_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() != right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { o != p(); }
    constexpr bool operator!=(const std::optional<T>& left, const restricted_property<Owner*, Access, Value>& right)
    {
        return left != right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { p() != o; }
    constexpr bool operator!=(const restricted_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() != right;
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { o < p(); }
    constexpr bool operator<(const std::optional<T>& left, const property<Owner, Access>& right)
    {
        return left < right();
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { p() < o; }
    constexpr bool operator<(const property<Owner, Access>& left, const std::optional<T>& right)
    {
        return left() < right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { o < p(); }
    constexpr bool operator<(const std::optional<T>& left, const auto_field<Owner*, Access, Value>& right)
    {
        return left < right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { p() < o; }
    constexpr bool operator<(const auto_field<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() < right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { o < p(); }
    constexpr bool operator<(const std::optional<T>& left, const auto_property<Owner*, Access, Value>& right)
    {
        return left < right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { p() < o; }
    constexpr bool operator<(const auto_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() < right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { o < p(); }
    constexpr bool operator<(const std::optional<T>& left, const restricted_property<Owner*, Access, Value>& right)
    {
        return left < right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { p() < o; }
    constexpr bool operator<(const restricted_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() < right;
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { o > p(); }
    constexpr bool operator>(const std::optional<T>& left, const property<Owner, Access>& right)
    {
        return left > right();
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { p() > o; }
    constexpr bool operator>(const property<Owner, Access>& left, const std::optional<T>& right)
    {
        return left() > right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { o > p(); }
    constexpr bool operator>(const std::optional<T>& left, const auto_field<Owner*, Access, Value>& right)
    {
        return left > right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { p() > o; }
    constexpr bool operator>(const auto_field<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() > right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { o > p(); }
    constexpr bool operator>(const std::optional<T>& left, const auto_property<Owner*, Access, Value>& right)
    {
        return left > right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { p() > o; }
    constexpr bool operator>(const auto_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() > right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { o > p(); }
    constexpr bool operator>(const std::optional<T>& left, const restricted_property<Owner*, Access, Value>& right)
    {
        return left > right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { p() > o; }
    constexpr bool operator>(const restricted_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() > right;
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { o <= p(); }
    constexpr bool operator<=(const std::optional<T>& left, const property<Owner, Access>& right)
    {
        return left <= right();
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { p() <= o; }
    constexpr bool operator<=(const property<Owner, Access>& left, const std::optional<T>& right)
    {
        return left() <= right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { o <= p(); }
    constexpr bool operator<=(const std::optional<T>& left, const auto_field<Owner*, Access, Value>& right)
    {
        return left <= right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { p() <= o; }
    constexpr bool operator<=(const auto_field<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() <= right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { o <= p(); }
    constexpr bool operator<=(const std::optional<T>& left, const auto_property<Owner*, Access, Value>& right)
    {
        return left <= right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { p() <= o; }
    constexpr bool operator<=(const auto_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() <= right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { o <= p(); }
    constexpr bool operator<=(const std::optional<T>& left, const restricted_property<Owner*, Access, Value>& right)
    {
        return left <= right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { p() <= o; }
    constexpr bool operator<=(const restricted_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() <= right;
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { o >= p(); }
    constexpr bool operator>=(const std::optional<T>& left, const property<Owner, Access>& right)
    {
        return left >= right();
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { p() >= o; }
    constexpr bool operator>=(const property<Owner, Access>& left, const std::optional<T>& right)
    {
        return left() >= right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { o >= p(); }
    constexpr bool operator>=(const std::optional<T>& left, const auto_field<Owner*, Access, Value>& right)
    {
        return left >= right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { p() >= o; }
    constexpr bool operator>=(const auto_field<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() >= right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { o >= p(); }
    constexpr bool operator>=(const std::optional<T>& left, const auto_property<Owner*, Access, Value>& right)
    {
        return left >= right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { p() >= o; }
    constexpr bool operator>=(const auto_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() >= right;
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { o >= p(); }
    constexpr bool operator>=(const std::optional<T>& left, const restricted_property<Owner*, Access, Value>& right)
    {
        return left >= right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { p() >= o; }
    constexpr bool operator>=(const restricted_property<Owner*, Access, Value>& left, const std::optional<T>& right)
    {
        return left() >= right;
    }
    template <typename T, typename Owner, typename Access>
    requires requires(const std::optional<T>& o, const property<Owner, Access>& p) { o <=> p(); }
    constexpr auto operator<=>(const std::optional<T>& left, const property<Owner, Access>& right)
    {
        return left <=> right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_field<Owner*, Access, Value>& p) { o <=> p(); }
    constexpr auto operator<=>(const std::optional<T>& left, const auto_field<Owner*, Access, Value>& right)
    {
        return left <=> right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const auto_property<Owner*, Access, Value>& p) { o <=> p(); }
    constexpr auto operator<=>(const std::optional<T>& left, const auto_property<Owner*, Access, Value>& right)
    {
        return left <=> right();
    }
    template <typename T, typename Owner, typename Access, typename Value>
    requires requires(const std::optional<T>& o, const restricted_property<Owner*, Access, Value>& p) { o <=> p(); }
    constexpr auto operator<=>(const std::optional<T>& left, const restricted_property<Owner*, Access, Value>& right)
    {
        return left <=> right();
    }

#if defined(__cpp_lib_expected)
    // std::expected<T, E> also compares with any type that compares with T, and it is always different if it holds an
    // error. A parameter that is not constant is a better match than the one of its operator.
    template <property_type P, typename T, typename E>
    requires is_expected_v<value_t<std::remove_cvref_t<P>>> &&
             requires(const std::remove_cvref_t<P>& p, const std::expected<T, E>& e) { p() == e; }
    constexpr bool operator==(P&& left, const std::expected<T, E>& right)
    {
        return std::as_const(left)() == right;
    }
    template <property_type P, typename T, typename E>
    requires is_expected_v<value_t<std::remove_cvref_t<P>>> &&
             requires(const std::remove_cvref_t<P>& p, const std::expected<T, E>& e) { e == p(); }
    constexpr bool operator==(const std::expected<T, E>& left, P&& right)
    {
        return left == std::as_const(right)();
    }
    // A constant property on the right side can be ambiguous, which is better than the wrong result.
    template <typename Owner, typename Access, typename T, typename E>
    requires is_expected_v<value_t<property<Owner, Access>>> &&
             requires(const property<Owner, Access>& p, const std::expected<T, E>& e) { p() == e; }
    constexpr bool operator==(const property<Owner, Access>& left, const std::expected<T, E>& right)
    {
        return left() == right;
    }
    template <typename Owner, typename Access, typename T, typename E>
    requires is_expected_v<value_t<property<Owner, Access>>> &&
             requires(const property<Owner, Access>& p, const std::expected<T, E>& e) { e == p(); }
    constexpr bool operator==(const std::expected<T, E>& left, const property<Owner, Access>& right)
    {
        return left == right();
    }
    template <typename Owner, typename Access, typename Value, typename T, typename E>
    requires is_expected_v<value_t<auto_property<Owner*, Access, Value>>> &&
             requires(const auto_property<Owner*, Access, Value>& p, const std::expected<T, E>& e) { p() == e; }
    constexpr bool operator==(const auto_property<Owner*, Access, Value>& left, const std::expected<T, E>& right)
    {
        return left() == right;
    }
    template <typename Owner, typename Access, typename Value, typename T, typename E>
    requires is_expected_v<value_t<auto_property<Owner*, Access, Value>>> &&
             requires(const auto_property<Owner*, Access, Value>& p, const std::expected<T, E>& e) { e == p(); }
    constexpr bool operator==(const std::expected<T, E>& left, const auto_property<Owner*, Access, Value>& right)
    {
        return left == right();
    }
    template <typename Owner, typename Access, typename Value, typename T, typename E>
    requires is_expected_v<value_t<restricted_property<Owner*, Access, Value>>> &&
             requires(const restricted_property<Owner*, Access, Value>& p, const std::expected<T, E>& e) { p() == e; }
    constexpr bool operator==(const restricted_property<Owner*, Access, Value>& left, const std::expected<T, E>& right)
    {
        return left() == right;
    }
    template <typename Owner, typename Access, typename Value, typename T, typename E>
    requires is_expected_v<value_t<restricted_property<Owner*, Access, Value>>> &&
             requires(const restricted_property<Owner*, Access, Value>& p, const std::expected<T, E>& e) { e == p(); }
    constexpr bool operator==(const std::expected<T, E>& left, const restricted_property<Owner*, Access, Value>& right)
    {
        return left == right();
    }
#endif
#pragma endregion
}  // namespace cpp_property::detail

namespace cpp_property
{
    // for generic code: whether a type is a property, and the type of its value
    using detail::property_type;
    template <property_type Property>
    using value_t = detail::value_t<Property>;
}  // namespace cpp_property

// The standard algorithms compare a property with a value only if both have a common reference, for example
// std::ranges::find(objects, 1, &Class::name).
template <cpp_property::property_type P, typename T, template <typename> typename PQualifier,
          template <typename> typename TQualifier>
requires (!cpp_property::property_type<T>) &&
         std::common_reference_with<cpp_property::detail::result_t<const P>, TQualifier<T>>
struct std::basic_common_reference<P, T, PQualifier, TQualifier>
{
    using type = std::common_reference_t<cpp_property::detail::result_t<const P>, TQualifier<T>>;
};
template <typename T, cpp_property::property_type P, template <typename> typename TQualifier,
          template <typename> typename PQualifier>
requires (!cpp_property::property_type<T>) &&
         std::common_reference_with<TQualifier<T>, cpp_property::detail::result_t<const P>>
struct std::basic_common_reference<T, P, TQualifier, PQualifier>
{
    using type = std::common_reference_t<TQualifier<T>, cpp_property::detail::result_t<const P>>;
};
template <cpp_property::property_type P, cpp_property::property_type Q, template <typename> typename PQualifier,
          template <typename> typename QQualifier>
requires (!std::same_as<P, Q>) &&
         std::common_reference_with<cpp_property::detail::result_t<const P>, cpp_property::detail::result_t<const Q>>
struct std::basic_common_reference<P, Q, PQualifier, QQualifier>
{
    using type =
        std::common_reference_t<cpp_property::detail::result_t<const P>, cpp_property::detail::result_t<const Q>>;
};

// clang-format off
// CPP_PROPERTY_OWNER(Class);
// Names the enclosing class. It is only necessary if CPP_PROPERTY_EXPLICIT_OWNER is defined.
#define CPP_PROPERTY_OWNER(...) using cpp_property_owner = __VA_ARGS__
#if defined(CPP_PROPERTY_EXPLICIT_OWNER)
#define CPP_PROPERTY_OWNER_(name)                                                                                      \
    using cpp_property_owner_##name = cpp_property_owner;                                                              \
    auto cpp_property_check_##name() -> typename ::cpp_property::detail::check_owner<decltype(this), cpp_property_owner_##name>::type
#elif CPP_PROPERTY_HAS_REFLECTION_
#define CPP_PROPERTY_OWNER_(name) using cpp_property_owner_##name = typename[:::std::meta::access_context::current().scope():]
#else
#define CPP_PROPERTY_OWNER_(name)                                                                                      \
    struct cpp_property_slot_##name                                                                                    \
    {                                                                                                                  \
    };                                                                                                                 \
    auto cpp_property_store_##name()                                                                                   \
        -> typename ::cpp_property::detail::owner_store<cpp_property_slot_##name, decltype(this)>::type;               \
    using cpp_property_owner_##name = ::cpp_property::detail::stored_owner_t<cpp_property_slot_##name>
#endif

// The type in front of CPP_PROPERTY_AUTO becomes the type of this helper, which is never instantiated. It is a template,
// because a template cannot be virtual, and it has a static variable, because a constexpr function cannot have one in
// C++20: a specifier in front of the macro would not reach the property, so it should be an error.
// The compiler shows its name if there is no type.
#define CPP_PROPERTY_TYPE_HELPER_(name)                                                                                \
    cpp_property_missing_type_before_prop_auto_##name(auto)                                                            \
    {                                                                                                                  \
        [[maybe_unused]] static int never = 0;                                                                         \
        for (;;) ++never;                                                                                              \
    }
#define CPP_PROPERTY_TYPE_(name)                                                                                       \
    ::cpp_property::detail::written_type_t<decltype(&cpp_property_owner_##name::template cpp_property_missing_type_before_prop_auto_##name<int>)>

// Gives the library access to the members that belong to the property `name`. The other arguments are members that depend
// on the kind of the property.
#define CPP_PROPERTY_ACCESS_(name, ...)                                                                                \
    struct cpp_property_access_##name                                                                                  \
    {                                                                                                                  \
        using owner = cpp_property_owner_##name;                                                                       \
        __VA_ARGS__                                                                                                    \
        template <typename CppPropertyOwner>                                                                           \
        CPP_PROPERTY_ALWAYS_INLINE_ static constexpr auto member() -> decltype(&CppPropertyOwner::name)                \
        {                                                                                                              \
            return &CppPropertyOwner::name;                                                                            \
        }                                                                                                              \
        template <typename CppPropertyOwner>                                                                           \
        CPP_PROPERTY_ALWAYS_INLINE_ static constexpr auto mark() -> decltype(&CppPropertyOwner::cpp_property_mark_##name) \
        {                                                                                                              \
            return &CppPropertyOwner::cpp_property_mark_##name;                                                        \
        }                                                                                                              \
        CPP_PROPERTY_ALWAYS_INLINE_ static void set(auto& owner, auto&& value, auto& field)                            \
        {                                                                                                              \
            owner.cpp_property_set_##name(static_cast<decltype(value)>(value), field);                                 \
        }                                                                                                              \
        static void set_result(auto& owner, auto& function, auto& field)                                               \
        {                                                                                                              \
            owner.cpp_property_set_##name(function(), field);                                                          \
        }                                                                                                              \
        template <typename CppPropertyOwner, typename CppPropertyAccess = cpp_property_access_##name>                  \
        static constexpr bool set_is_noexcept()                                                                        \
        {                                                                                                              \
            return noexcept(::std::declval<CppPropertyOwner&>().cpp_property_set_##name(::std::declval<::cpp_property::detail::setter_value_t<CppPropertyOwner, CppPropertyAccess>>(), ::cpp_property::detail::no_field{})); \
        }                                                                                                              \
        template <typename CppPropertyOwner, typename CppPropertyValue, typename CppPropertyAccess = cpp_property_access_##name> \
        static auto find_setter(int)                                                                                   \
            -> decltype(CppPropertyOwner::cpp_property_setter(CppPropertyAccess{}, ::std::declval<CppPropertyValue>()), ::std::true_type{}); \
        template <typename CppPropertyOwner, typename CppPropertyValue>                                                \
        static auto find_setter(...) -> ::std::false_type;                                                             \
    }

#define CPP_PROPERTY_MARK_(name)                                                                                       \
    CPP_PROPERTY_NO_UNIQUE_ADDRESS_ ::cpp_property::detail::copy_mark<cpp_property_owner_##name*, cpp_property_access_##name> cpp_property_mark_##name{}

// The type of the getter follows the macro, so the property looks it up when it is used.
#define CPP_PROPERTY_GET_(name)                                                                                        \
    using cpp_property_write_the_type_after_prop_get_##name = void;  /* prop_get(name) -> type */                      \
    CPP_PROPERTY_OWNER_(name);                                                                                         \
    CPP_PROPERTY_ACCESS_(name,                                                                                         \
        using field_type = ::cpp_property::detail::no_field;                                                           \
        using accessors = ::cpp_property::detail::get_and_set;                                                         \
        template <typename CppPropertyOwner>                                                                           \
        static auto getter() -> decltype(&CppPropertyOwner::cpp_property_get_##name);                                  \
        CPP_PROPERTY_ALWAYS_INLINE_ static auto get(const auto& owner) -> decltype(owner.cpp_property_get_##name())    \
        {                                                                                                              \
            return owner.cpp_property_get_##name();                                                                    \
        });                                                                                                            \
    CPP_PROPERTY_MARK_(name);                                                                                          \
    CPP_PROPERTY_NO_UNIQUE_ADDRESS_ ::cpp_property::detail::property<cpp_property_owner_##name, cpp_property_access_##name> name{}

#if defined(__GNUC__) && !defined(__clang__)
#define CPP_PROPERTY_REDUNDANT_BEGIN_ _Pragma("GCC diagnostic push") _Pragma("GCC diagnostic ignored \"-Wredundant-decls\"")
#define CPP_PROPERTY_REDUNDANT_END_ _Pragma("GCC diagnostic pop")
#else
#define CPP_PROPERTY_REDUNDANT_BEGIN_
#define CPP_PROPERTY_REDUNDANT_END_
#endif

// Only for a parameter that the user writes: the scope of the reflection would be the lambda.
#define CPP_PROPERTY_ONE_PARAMETER_(...)                                                                               \
    static_assert(::cpp_property::detail::has_one_parameter<decltype([]([[maybe_unused]] __VA_ARGS__) {})>, "a setter has one parameter")

// The friend tells that there is a setter, whatever its parameter is. It can be declared again for each overload.
#define CPP_PROPERTY_SET_(name, ...)                                                                                   \
    CPP_PROPERTY_REDUNDANT_BEGIN_                                                                                      \
    template <typename>                                                                                                \
    friend auto cpp_property_has_setter(cpp_property_access_##name) -> ::std::true_type;                               \
    CPP_PROPERTY_REDUNDANT_END_                                                                                        \
    static_assert(::cpp_property::detail::has_any_setter<cpp_property_access_##name>, "declare prop_set before the first use of the property in the class"); \
    static_assert(::std::same_as<typename cpp_property_access_##name::accessors, ::cpp_property::detail::get_and_set>, "a property with prop_auto(name, get) cannot have prop_set; write prop_auto(name)"); \
    static_assert(::cpp_property::detail::has_named_type<cpp_property_owner_##name, cpp_property_access_##name>, "a property with a setter needs a type: prop_get(name) -> type { ... }"); \
    auto cpp_property_check_set_##name(__VA_ARGS__) -> typename ::cpp_property::detail::check_owner<decltype(this), cpp_property_owner_##name>::type; \
    static void cpp_property_setter(cpp_property_access_##name, __VA_ARGS__)
#define CPP_PROPERTY_FIELD_(name) [[maybe_unused]] ::cpp_property::detail::field_parameter_t<typename cpp_property_access_##name::field_type> field
#define CPP_PROPERTY_VALUE_(name) typename ::cpp_property::detail::setter_value<cpp_property_owner_##name, cpp_property_access_##name>::type value

#define CPP_PROPERTY_CHECK_GETTER_(name) static_assert(::cpp_property::detail::is_declared<struct cpp_property_access_##name>, "prop_set needs a getter with the same name in front of it: prop_get(name) or prop_auto(name)")
#define CPP_PROPERTY_BASE_(name) ::cpp_property::detail::base_access<struct cpp_property_access_##name>::type
#define CPP_PROPERTY_SET_PLAIN_CUSTOM_(name, ...)                                                                      \
    CPP_PROPERTY_CHECK_GETTER_(name);                                                                                  \
    CPP_PROPERTY_SET_(name, __VA_ARGS__);                                                                              \
    void cpp_property_set_##name(__VA_ARGS__, CPP_PROPERTY_FIELD_(name))
#define CPP_PROPERTY_SET_PLAIN_(name) CPP_PROPERTY_SET_PLAIN_CUSTOM_(name, CPP_PROPERTY_VALUE_(name))
#define CPP_PROPERTY_SET_VIRTUAL_CUSTOM_(name, ...)                                                                    \
    static_assert(::std::same_as<typename cpp_property_access_##name::field_type, ::cpp_property::detail::no_field>, "prop_virtual_set needs prop_virtual_get instead of prop_auto"); \
    CPP_PROPERTY_SET_(name, __VA_ARGS__);                                                                              \
    virtual void cpp_property_set_##name(__VA_ARGS__, CPP_PROPERTY_FIELD_(name))
#define CPP_PROPERTY_SET_VIRTUAL_(name) CPP_PROPERTY_SET_VIRTUAL_CUSTOM_(name, CPP_PROPERTY_VALUE_(name))
#define CPP_PROPERTY_SET_OVERRIDE_CUSTOM_(name, ...) void cpp_property_set_##name(__VA_ARGS__, [[maybe_unused]] ::cpp_property::detail::no_field field) override
#define CPP_PROPERTY_SET_OVERRIDE_(name)                                                                               \
    void cpp_property_set_##name(::cpp_property::detail::setter_value_t<typename CPP_PROPERTY_BASE_(name)::owner, typename CPP_PROPERTY_BASE_(name)> value, [[maybe_unused]] ::cpp_property::detail::no_field field) \
        noexcept(CPP_PROPERTY_BASE_(name)::template set_is_noexcept<typename CPP_PROPERTY_BASE_(name)::owner>()) override

#define CPP_PROPERTY_AUTO_PLAIN_(name) CPP_PROPERTY_AUTO_FIELD_(name, auto_property, CPP_PROPERTY_MARK_(name);, ::cpp_property::detail::get_and_set)
#define CPP_PROPERTY_AUTO_PLAIN_ACCESSORS_(name, text)                                                                 \
    CPP_PROPERTY_AUTO_FIELD_(name, restricted_property, , ::cpp_property::detail::accessors_of<::cpp_property::detail::parse_accessors(text)>::type)
// The mark is not necessary without a setter.
#define CPP_PROPERTY_AUTO_FIELD_(name, kind, mark, ...)                                                                \
    CPP_PROPERTY_TYPE_HELPER_(name)                                                                                    \
    CPP_PROPERTY_OWNER_(name);                                                                                         \
    using cpp_property_field_##name = CPP_PROPERTY_TYPE_(name);                                                        \
    CPP_PROPERTY_ACCESS_(name,                                                                                         \
        using field_type = cpp_property_field_##name;                                                                  \
        using result_type = const cpp_property_field_##name&;                                                          \
        using accessors = __VA_ARGS__;);                                                                               \
    mark                                                                                                               \
    ::cpp_property::detail::kind<cpp_property_owner_##name*, cpp_property_access_##name, ::cpp_property::detail::associated_t<cpp_property_access_##name>> name

#define CPP_PROPERTY_SET_OUTSIDE_(name) cpp_property_set_##name(CPP_PROPERTY_VALUE_(name), CPP_PROPERTY_FIELD_(name))
#define CPP_PROPERTY_SET_OUTSIDE_CUSTOM_(name, ...) cpp_property_set_##name(__VA_ARGS__, CPP_PROPERTY_FIELD_(name))

// The public macros. Each has a short name, see the end of the file.

// type CPP_PROPERTY_AUTO(name) = initial value;
// Declares a property with its own field. A setter can follow to replace the default one. The accessors can be limited:
// CPP_PROPERTY_AUTO(name, get) or CPP_PROPERTY_AUTO(name, get, private set)
// CPP_PROPERTY_AUTO(name, get&) has no setter, but its getter returns a reference that can modify the value.
#define CPP_PROPERTY_AUTO(name, ...) CPP_PROPERTY_AUTO_PLAIN_##__VA_OPT__(ACCESSORS_)(name __VA_OPT__(, #__VA_ARGS__))

// CPP_PROPERTY_GET(name) { ... } or CPP_PROPERTY_GET(name) -> type { ... }
// Declares a property and its getter. It is read-only without a setter. As for any function, the type can be omitted.
#define CPP_PROPERTY_GET(name)                                                                                         \
    CPP_PROPERTY_GET_(name);                                                                                           \
    [[nodiscard]] auto cpp_property_get_##name() const

// CPP_PROPERTY_SET(name) { ... } or CPP_PROPERTY_SET(name, parameter) { ... }
// Defines a setter. `value` is the new value, and `field` is the field of CPP_PROPERTY_AUTO.
#define CPP_PROPERTY_SET(name, ...) __VA_OPT__(CPP_PROPERTY_ONE_PARAMETER_(__VA_ARGS__);) CPP_PROPERTY_SET_PLAIN_##__VA_OPT__(CUSTOM_)(name __VA_OPT__(,) __VA_ARGS__)

// CPP_PROPERTY_VIRTUAL_GET(name) -> type { ... } and CPP_PROPERTY_VIRTUAL_SET(name) { ... }
// The same with virtual accessors, which can also be pure: CPP_PROPERTY_VIRTUAL_GET(name) -> type = 0;
#define CPP_PROPERTY_VIRTUAL_GET(name)                                                                                 \
    CPP_PROPERTY_GET_(name);                                                                                           \
    [[nodiscard]] virtual auto cpp_property_get_##name() const
#define CPP_PROPERTY_VIRTUAL_SET(name, ...) __VA_OPT__(CPP_PROPERTY_ONE_PARAMETER_(__VA_ARGS__);) CPP_PROPERTY_SET_VIRTUAL_##__VA_OPT__(CUSTOM_)(name __VA_OPT__(,) __VA_ARGS__)

// CPP_PROPERTY_OVERRIDE_GET(name) { ... } and CPP_PROPERTY_OVERRIDE_SET(name) { ... }
// Override the virtual accessors of a property of a base class, with the same types. Each can be overridden alone. If the
// base class depends on a template parameter, the types are necessary: CPP_PROPERTY_OVERRIDE_GET(name, type) { ... } and
// CPP_PROPERTY_OVERRIDE_SET(name, type value) { ... }
#define CPP_PROPERTY_OVERRIDE_GET(name, ...) CPP_PROPERTY_GET_OVERRIDE_##__VA_OPT__(CUSTOM_)(name __VA_OPT__(,) __VA_ARGS__)
#define CPP_PROPERTY_GETTER_(name) ::cpp_property::detail::getter_result<decltype(CPP_PROPERTY_BASE_(name)::template getter<typename CPP_PROPERTY_BASE_(name)::owner>())>
#define CPP_PROPERTY_GET_OVERRIDE_(name) [[nodiscard]] typename CPP_PROPERTY_GETTER_(name)::type cpp_property_get_##name() const noexcept(CPP_PROPERTY_GETTER_(name)::is_noexcept) override
#define CPP_PROPERTY_GET_OVERRIDE_CUSTOM_(name, ...) [[nodiscard]] __VA_ARGS__ cpp_property_get_##name() const override
#define CPP_PROPERTY_OVERRIDE_SET(name, ...) CPP_PROPERTY_SET_OVERRIDE_##__VA_OPT__(CUSTOM_)(name __VA_OPT__(,) __VA_ARGS__)

// Base::CPP_PROPERTY_CALL_GET(name) and Base::CPP_PROPERTY_CALL_SET(name, value)
// Call the accessors of a base class from an overriding accessor.
#define CPP_PROPERTY_CALL_GET(name) cpp_property_get_##name()
#define CPP_PROPERTY_CALL_SET(name, ...) cpp_property_set_##name(__VA_ARGS__, ::cpp_property::detail::no_field_value)

// auto Class::CPP_PROPERTY_DEFINE_GET(name) -> type { ... } and void Class::CPP_PROPERTY_DEFINE_SET(name) { ... }
// Define the accessors that a class only declares, for example in another file.
#define CPP_PROPERTY_DEFINE_GET(name) cpp_property_get_##name() const
#define CPP_PROPERTY_DEFINE_SET(name, ...) CPP_PROPERTY_SET_OUTSIDE_##__VA_OPT__(CUSTOM_)(name __VA_OPT__(,) __VA_ARGS__)

#if !defined(CPP_PROPERTY_NO_SHORT_MACROS)
#define prop_auto(name, ...) CPP_PROPERTY_AUTO_PLAIN_##__VA_OPT__(ACCESSORS_)(name __VA_OPT__(, #__VA_ARGS__))
#define prop_get(name) CPP_PROPERTY_GET(name)
#define prop_set(...) CPP_PROPERTY_SET(__VA_ARGS__)
#define prop_virtual_get(name) CPP_PROPERTY_VIRTUAL_GET(name)
#define prop_virtual_set(...) CPP_PROPERTY_VIRTUAL_SET(__VA_ARGS__)
#define prop_override_get(...) CPP_PROPERTY_OVERRIDE_GET(__VA_ARGS__)
#define prop_override_set(...) CPP_PROPERTY_OVERRIDE_SET(__VA_ARGS__)
#define prop_call_get(name) CPP_PROPERTY_CALL_GET(name)
#define prop_call_set(...) CPP_PROPERTY_CALL_SET(__VA_ARGS__)
#define prop_define_get(name) CPP_PROPERTY_DEFINE_GET(name)
#define prop_define_set(...) CPP_PROPERTY_DEFINE_SET(__VA_ARGS__)
#define prop_owner(...) CPP_PROPERTY_OWNER(__VA_ARGS__)
#endif
// clang-format on
