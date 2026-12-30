# Design

This page explains how the library works, for contributors and for users who need the details. The [README](../README.md) explains how to use it.

## The place of the object

A property of `prop_get` has no data. Its address leads to the object: the pointer to member `&Owner::name` holds the distance between the two, and the library subtracts it. This relies on the representation of pointers and pointers to members, as `container_of` in C does. The tests cover GCC, Clang, Apple Clang and MSVC, including virtual inheritance.

## The type of the class

The macros need the type of the enclosing class, which they do not get as an argument.

| Condition | Method |
| --- | --- |
| C++26 reflection is available | `std::meta::access_context::current().scope()` |
| `CPP_PROPERTY_EXPLICIT_OWNER` is defined | the class names itself with `prop_owner` |
| otherwise | friend injection |

[CWG 2118](https://cplusplus.github.io/CWG/issues/2118.html) may prohibit friend injection in the future. To avoid it today, define `CPP_PROPERTY_EXPLICIT_OWNER` before every include:

```cpp
#define CPP_PROPERTY_EXPLICIT_OWNER
#include "cpp_property.hpp"

class A
{
public:
    prop_owner(A);
    int prop_auto(num) = 0;
};
```

Without `CPP_PROPERTY_EXPLICIT_OWNER`, `prop_owner` has no effect, so a header can support both.

## The type of a getter

`prop_get(name)` ends with `auto cpp_property_get_name() const`, and the user continues with an optional type and the body. The property is declared before that, so its class template cannot depend on the type. It looks the type up when it is used.

A conversion function needs a type, though. `operator decltype(auto)() const` lets the compiler deduce it when it is needed. The conversion is not a template, so all standard conversions of the value work and overloads are selected as for the value. A reference becomes a reference to a constant, because a modification would not call the setter, and `o.x += 1` would work without one. Clang does not deduce the type for a `switch` statement, which is why it needs `()`.

## Values that a setter accepts

A setter without its own parameter, and the default setter of `prop_auto`, accept a value if it converts to the type of the property, or if the type can be both constructed and assigned from it. The latter allows `std::string_view` for a `std::string`. A number for a `std::string` is assignable, but there is no such constructor, so it is an error.

## Memory

The empty members of the library have the attribute `[[no_unique_address]]`, so they take no memory. MSVC ignores this attribute and has `[[msvc::no_unique_address]]` instead. With it, MSVC 19.52 can place a member of a derived class at the address of a member of its base class, if both classes have such empty members. The library therefore does not use an attribute with MSVC, and each empty member takes one byte: two for `prop_get`, and one for `prop_auto` unless its accessors are limited.

## Assignments

`a.x = b.x` must call the accessors, and `a = b` must not. For the property, both are the same call of its assignment operator. Each property that can have a setter therefore has an empty member in front of it, the mark. The assignment of the object assigns all members in the order of their declaration, so it assigns the mark directly before the property. An assignment that a person writes does not touch the mark.

The library uses the best method that the compiler supports. `caller_probe` checks at compile time that it works, otherwise the last one applies.

| Method | Compiler |
| --- | --- |
| Reflection finds the calling function | GCC 16 with C++26 reflection |
| The name of a closure type tells the calling function | GCC 14 or later |
| The mark writes the address of the property to a thread-local variable, and the property compares it with its own address | all others, and with `CPP_PROPERTY_EXPLICIT_OWNER` |

Consequences:

*   The assignment of an object with setters is neither trivial nor `constexpr`. An object whose properties have no setter remains trivially copyable. The copy constructor does nothing extra.
*   GCC declares the implicit assignment on demand, so `std::is_trivially_copyable` of a class with setters can be `true` until its first assignment. Both ways to copy give the same result. Default the assignment operator explicitly if the trait must be `false` everywhere.
*   With the thread-local variable, do not assign objects with setters in a signal handler, or in fibers that move to another thread.
*   Within its class, `x = other.x` compiles for a read-only property, but it does nothing for `prop_get` and copies the field of `prop_auto`. Everywhere else it is an error.
*   If no setter takes the value of the property, `x = other.x` within the class is an error with the first two methods. With the last one, it compiles and does not call the setter, but it copies the field of `prop_auto`.

## Comparisons

A defaulted comparison of the class compares all members, including the properties. A getter could be expensive, return NaN, or return an object of the same class, which would compare itself without end. The mark therefore also announces the comparison, and a property of `prop_get` is then equal without a call of its getter. A property of `prop_auto` is a field and compares its value.

GCC 14 or later detects the calling function at compile time, as for assignments. GCC 16 with reflection does not always see the right function if a constraint uses the comparison first, so the library uses the thread-local variable there.

## Setters and access control

`prop_set` declares a static function in the section where it is written. A concept outside of the class can call it only if it is public, which decides whether the assignment operator of the property is public. The class itself is a friend of its properties. This is why friends of the class cannot use a private setter with `=`. A derived class calls the protected function behind the setter with `prop_call_set`.

A setter has a hidden second parameter for `field`. It is an empty class for `prop_get`, which is passed by value, so a setter has the same calling convention as a member function with one parameter.

The result of a concept can be cached by the compiler. All `prop_set` of a property must therefore come before its first use in a declaration of the class, such as `decltype(x = 0)`. The library reports a use before the first one.
