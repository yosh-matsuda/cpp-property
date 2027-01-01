# cpp-property

C#-like properties for C++20, in one header.

```cpp
class Player
{
    double x_ = 0;
    std::string name_ = "none";

public:
    int prop_auto(level) = 1;                             // public int Level { get; set; } = 1;
    int prop_auto(hits, get, private set) = 0;            // public int Hits { get; private set; } = 0;

    prop_get(twice) { return x_ * 2; }                    // public double Twice => x_ * 2;
    prop_get(name) -> const auto& { return name_; }       // public string Name => name;

    prop_get(x) -> double { return x_; }                  // public double X { get => x; set => ...; }
    prop_set(x) { x_ = std::max(value, 0.0); }
};

player.x += 1.5;                                          // calls the getter and the setter
```

*   **Looks like C#**: automatic properties, computed properties, private setters, `value` and `field`.
*   **Zero overhead**: a property takes no memory besides its value, and an optimized build compiles an access to the same code as a member function. See [Performance](#performance) for the exceptions.
*   **Behaves like the value**: operators, conversions, comparisons, streams and `std::format` work.
*   **Copies as usual**: classes with properties can be copied, moved, sorted and compared.

**Contents**: [Quick start](#quick-start) · [C# and C++](#c-and-c) · [Declaring properties](#declaring-properties) · [Using properties](#using-properties) · [Differences from C#](#differences-from-c) · [Recipes](#recipes) · [Reference](#reference) · [Performance](#performance) · [Limitations](#limitations) · [Migration from 0.x](#migration-from-0x)

## Quick start

Copy the `include` directory into your project, or use CMake:

```cmake
add_subdirectory(cpp-property)              # or, after an installation: find_package(cpp_property CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE cpp_property::cpp_property)
```

| Compiler | Version |
| --- | --- |
| GCC | 13 or later |
| Clang | 18 or later |
| Apple Clang | tested with Xcode 26 |
| MSVC | Visual Studio 2026 with `/Zc:preprocessor`, which the CMake target adds |

Write a class:

```cpp
#include <algorithm>
#include <iostream>
#include <string>
#include "cpp_property.hpp"

class Player
{
    double x_ = 0;
    std::string name_ = "none";

public:
    // a value with the default getter and setter
    int prop_auto(level) = 1;

    // everyone can read it, only the class can write it
    int prop_auto(hits, get, private set) = 0;
    void hit() { ++hits; }

    // read-only and computed
    prop_get(twice) { return x_ * 2; }

    // a getter and a setter
    prop_get(x) -> double { return x_; }
    prop_set(x) { x_ = std::max(value, 0.0); }

    prop_get(name) -> const std::string& { return name_; }
    prop_set(name) { name_ = std::move(value); }
};

int main()
{
    Player player;
    player.name = "zunda";
    player.level += 2;
    player.x = -5;  // the setter limits it to 0
    player.x += 1.5;
    player.hit();
    std::cout << player.name << ' ' << player.level << ' ' << player.twice << ' ' << player.hits << '\n';

    if (player.name == "zunda") std::cout << player.name->size() << '\n';

    auto copy = player;
    copy.level = 9;
    std::cout << player.level << ' ' << copy.level << '\n';
}
```

## C# and C++

| C# | cpp-property |
| --- | --- |
| `public int Level { get; set; } = 1;` | `int prop_auto(level) = 1;` |
| `public int Hits { get; private set; }` | `int prop_auto(hits, get, private set) = 0;` |
| `public int X { get; protected set; }` | a member variable, `prop_get(x) -> int { return x_; }` and `prop_set(x) { x_ = value; }` in a protected section |
| `public int Id { get; } = 7;`, `{ get; init; }` | `int prop_auto(id, get) = 7;` |
| `public List<int> Items { get; } = new();` | `std::vector<int> prop_auto(items, get&) = {};` |
| `public double Area => w * h;` | `prop_get(area) { return w * h; }` |
| `public string Name => name;` | `prop_get(name) -> const auto& { return name_; }` |
| `public double X { get => x; set => x = value; }` | `prop_get(x) -> double { return x_; }`<br>`prop_set(x) { x_ = value; }` |
| `public int Level { get; set => field = Math.Min(value, 10); }` | `int prop_auto(level) = 0;`<br>`prop_set(level) { field = std::min(value, 10); }` |
| `public virtual int Id { get { ... } set { ... } }` | `prop_virtual_get(id) -> int { ... }`<br>`prop_virtual_set(id) { ... }` |
| `public override int Id { get { ... } set { ... } }` | `prop_override_get(id) { ... }`<br>`prop_override_set(id) { ... }` |
| `base.Id = value;` | `Base::prop_call_set(id, value);` |
| `var a = o.X;` | `auto a = o.x();` |
| `(int)o.Kind` | `static_cast<int>(o.kind)` |
| `o.Clicked();` for a delegate | `o.clicked()();` |

## Declaring properties

### `prop_auto`: a property with its own field

Write the type in front, as for a member variable, and an optional initial value behind.

```cpp
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "cpp_property.hpp"

struct Settings
{
    std::string prop_auto(title) = "untitled";
    std::map<int, std::string> prop_auto(names) = {};
    std::vector<int> prop_auto(sizes) = {1, 2, 3};
    int prop_auto(id, get) = 0;
};

int main()
{
    Settings settings{.title = "example", .id = 5};
    settings.names = {{1, "one"}, {2, "two"}};

    // the value is read-only: change a copy and assign it
    std::vector<int> sizes = settings.sizes;
    sizes.push_back(4);
    settings.sizes = std::move(sizes);
}
```

The getter returns a `const` reference to the value without a copy: `const std::string& title = settings.title;`. `auto title = settings.title();` makes a copy.

The accessors can be limited:

| Declaration | Write access |
| --- | --- |
| `int prop_auto(x) = 0;` | everyone |
| `int prop_auto(x, get, private set) = 0;` | the class itself |
| `int prop_auto(x, get) = 0;` | nobody. Set the value with an initial value, in a designated initializer or in the initializer list of a constructor |
| `std::vector<int> prop_auto(x, get&) = {};` | nobody can assign it, but everyone can modify its content: `o.x->push_back(1)`. See [Content of the value](#content-of-the-value) |

Other spellings, such as `get, set`, are errors. Without an initial value, a number is 0.

`prop_set(x)` can follow the first form to replace the default setter. In the setter, `field` is the value of the property.

### `prop_get`: a getter

A getter is a `const` member function. Its type follows the rules of C++:

| Declaration | Returns | Use it for |
| --- | --- | --- |
| `prop_get(area) { return w * h; }` | a value | computed properties |
| `prop_get(items) -> const auto& { return items_; }` | a constant reference | showing a member without a copy |
| `prop_get(x) -> double { return x_; }` | the type that you write | properties with a setter |

A getter without a type always returns a value, like any function that returns `auto`. If you forget `-> const auto&` for a member, reading the property makes a copy, but the result is never wrong. A member that cannot be copied, such as `std::unique_ptr`, needs `-> const auto&`. `-> const auto&` is wrong for a computed value, because the value would not exist any more. Compilers warn about it. `-> decltype(auto)` works as for any function.

A type without `auto` is necessary if `prop_set` follows, for `prop_virtual_get`, if the getter is defined outside of the class, and with Clang if the class has a defaulted `operator<=>`.

### `prop_set`: a setter

`value` is the new value. Its type is the type of the property without `const` and reference. It is a copy, or it is moved from an object that is not needed any more, so `x_ = std::move(value);` avoids another copy. A setter can also have one parameter of its own, and it can be overloaded:

```cpp
#include <string>
#include <string_view>
#include "cpp_property.hpp"

class Label
{
    std::string text_;

public:
    prop_get(text) -> const std::string& { return text_; }
    prop_set(text, std::string_view new_text) { text_ = new_text; }
    prop_set(text, int number) { text_ = std::to_string(number); }
};

int main()
{
    Label label;
    label.text = "abc";
    label.text = 42;
}
```

A property without `prop_set` is read-only. With `prop_set` in a private section, only the class itself can write the property. With `prop_set` in a protected section, a derived class writes `prop_call_set(x, value)`.

`prop_set` belongs to a getter in the same class. A derived class that changes the setter needs `prop_virtual_set` in the base class.

### Virtual properties

```cpp
#include <iostream>
#include "cpp_property.hpp"

class Slider
{
    int position_ = 0;

public:
    virtual ~Slider() = default;
    prop_virtual_get(position) -> int { return position_; }
    prop_virtual_set(position) { position_ = value; }
    prop_virtual_get(length) -> int = 0;
};

class SnappingSlider : public Slider
{
public:
    prop_override_get(length) { return 100; }
    prop_override_set(position) { Slider::prop_call_set(position, value / 10 * 10); }
};

int main()
{
    SnappingSlider slider;
    slider.position = 47;
    std::cout << slider.position << '\n';
}
```

*   The overriding accessors have the type of the property in the base class. Each of them can be overridden alone. Repeat the parameter of a setter that has its own: `prop_override_set(name, parameter)`.
*   `Base::prop_call_get(name)` and `Base::prop_call_set(name, value)` call the accessors of a base class. `Slider::position = value` in the setter above would call the same setter again without end.
*   `prop_override_get` takes no `-> type`. Words such as `final` can follow it: `prop_override_get(name) final { }`.
*   `prop_get(name) -> type override { }` overrides a getter and declares a new property at the same time. Use it to add a setter to a property that is read-only in the base class, or to return a pointer to a derived class. As for any function, it also overrides without the word `override`.
*   A constructor calls the accessors of its own class and not those of a derived class.

### Definitions in a source file

Declare the accessors in the class and define them with `prop_define_get` and `prop_define_set`. This is not possible for class templates.

```cpp
#include <string>
#include "cpp_property.hpp"

// document.hpp
class Document
{
    std::string text_;

public:
    prop_get(text) -> const std::string&;
    prop_set(text);
};

// document.cpp
auto Document::prop_define_get(text) -> const std::string& { return text_; }
void Document::prop_define_set(text) { text_ = std::move(value); }
```

## Using properties

| Expression | Meaning |
| --- | --- |
| `o.x` | the property. It converts to the value where a type is expected |
| `o.x()` | calls the getter and returns what the getter returns |
| `o.x = v`, `o.x += v`, `++o.x`, `std::cin >> o.x` | call the setter. `>>` needs a public setter |
| `o.x->member`, `o.x[i]`, `*o.x`, `for (auto& e : o.x)` | access the content of the value |

### When to write `()`

C++ needs `()` where it cannot know that you want the value. Without it, these cases are compile errors, except where the table says otherwise.

| Instead of | Write |
| --- | --- |
| `auto a = o.x;`, `[a = o.x]`, `[](auto& o) { return o.x; }` | `auto a = o.x();` |
| `std::max(o.x, 3)`, `std::visit(f, o.x)` and other templates that deduce the type | `std::max(o.x(), 3)` |
| `std::filesystem::path p = o.text;` and other conversions of the value by a constructor or a conversion function | `std::filesystem::path p = o.text();` |
| `static_cast<Derived*>(o.base)`, `dynamic_cast<Derived*>(o.base)` | `static_cast<Derived*>(o.base())` |
| `flag ? o.x : 0` with `prop_auto` | `flag ? o.x() : 0` |
| `f(o.x)` if `f` has overloads for several types that the value converts to, such as `const std::string&` and `std::string_view`, or smart pointers to a base class and to a derived class | `f(o.x())` |
| `if (o.x)` if the value is a `std::optional<bool>` | `if (o.x.has_value())` or `if (o.x().value())` |
| `switch (o.x)` with `prop_get` | `switch (o.x())` |
| `printf("%d", o.x)` | `printf("%d", o.x())` |
| `std::format("{:{}}", o.x, o.width)` | `std::format("{:{}}", o.x, o.width())`. The former can also compile and throw `std::format_error` |
| `o.text.size()` | `o.text().size()` or `o.text->size()` |
| `o.callback(1)` | `o.callback()(1)`. `o.callback()` only returns the function |
| `o.kind == s.kind` if `s.kind` is a bit-field of an enumeration type | `o.kind() == s.kind` |
| `f = o.callback;` for a variable `std::function<void()> f` | `f = o.callback();` |
| `V sum = o.vector + v;` if the getter returns a `std::valarray` or an Eigen matrix by value | `V sum = o.vector() + v;`. The former compiles and reads an object that does not exist any more |
| `std::chrono::seconds(o.x)` if `x` is a `double` | `std::chrono::duration<double>(o.x())`. The former compiles and drops the fraction |

A property cannot be passed by reference, as in C#: `std::getline(stream, o.text)` is an error. Use a local variable. Instead of `std::swap(a.x, b.x)`, write `std::tie(a.x, b.x) = std::tuple(b.x(), a.x())`.

Algorithms accept a pointer to a property as a projection: `std::ranges::sort(players, {}, &Player::level)`, `std::ranges::find(players, 5, &Player::level)`.

### Content of the value

`o.x` is a property and not the value itself, and C++ does not let a class forward `.` to another object. `->` and `[]` do it instead: write `o.list->size()` or `o.list().size()`, and `o.list[0]`.

| Value | `o.x->member` accesses |
| --- | --- |
| containers and other classes | the member of the value, like `o.x().member` |
| pointers, smart pointers and `std::optional` | the member of the object inside, like `o.x()->member`. Use `o.x().get()` for a member of the smart pointer itself. `o.x.has_value()`, `o.x.value()` and `o.x.value_or(v)` work directly |

`->`, `[]`, `*` and the range-based `for` use the result of the getter, for every kind of property. `o.list->push_back(4)` and `o.list[0] = 5` work only if the getter returns a reference that is not `const`:

| Getter | Content |
| --- | --- |
| `prop_auto(list)`, `prop_get(list) -> const auto& { return list_; }` | read-only, without a copy |
| `prop_get(list) { return list_; }` | read-only. Each access copies the whole value, also `o.list[i]` in a loop |
| `prop_auto(list, get&)` | can be modified by everyone. The getter returns `std::vector<int>&`, and a `const` reference if the object is `const` |
| `prop_get(list) -> std::vector<int>& { return list_; }` | can be modified by everyone, also if the object is `const`, and without the setter. `list_` must be `mutable`, because a getter is `const` |

*   To change content that is read-only, assign a modified copy: `auto list = o.list(); list.push_back(4); o.list = list;`. This also applies to the class itself with `prop_auto(list, get, private set)`. If only the class changes the content, use a member variable and `prop_get(list) -> const auto& { return list_; }`.
*   `o.list` alone converts only to a `const` reference. Write `o.list()` where a function needs `std::vector<int>&`. `o.list() = {}` replaces the whole value.
*   A `const` pointer does not make its object `const`. `o.pointer->member = 1` works for every property that is a pointer or a smart pointer.
*   `[]` of a `const std::map` does not exist. Use `o.map->at(key)`.
*   If a getter returns by value, `o.list[i]` and `*o.x` return the element by value, too. The range-based `for` calls such a getter once. It calls a getter that returns a reference twice, for the beginning and the end. If this getter computes the container again for each call, write `for (auto& e : o.list())`.
*   `make().x()` of a temporary object with `prop_auto` returns the value instead of a reference. `const auto& r = make().x();` is therefore valid, whereas the reference in `const std::string& r = make().x;` would dangle. `std::move(o).x()` moves the value out of the object for `prop_auto(x)` without a setter and for `prop_auto(x, get&)`. Otherwise, it returns a copy, and it is an error if the value cannot be copied.

## Differences from C\#

*   **Initial values do not call the setter.** This includes the default value, `A{.level = 50}` and the initializer list of a constructor. An object initializer of C# calls the setter. To check a value, assign it in the body of the constructor.
*   **An assignment returns the property.** After `y = (o.level = 50)`, `y` is the value that the setter stored.
*   **The assignment of an object copies it.** `a = b` copies all fields and never calls a setter, whereas `a.x = b.x` always does. C# has the same rule for a `struct`.
*   **The comparison of an object compares its fields**, like a `record`. A defaulted `operator==` or `operator<=>` of the class does not call the getters of `prop_get`, whereas `a.x == b.x` does. The type of each getter must have the operator nevertheless.
*   **`std::cin >> o.x` keeps the value on failure** if the property has a setter. Without a setter, the value changes as that of a variable does, for example to 0.
*   **The order of evaluation is that of C++.** C# evaluates `o.X + o.Next()` from left to right, and C++ does not specify the order. If `next()` changes the property, use two statements.
*   **A container is a value.** `public List<int> Items { get; } = new();` of C# allows `o.Items.Add(4)`, because the property refers to the list. Write `std::vector<int> prop_auto(items, get&) = {};` and `o.items->push_back(4)`.
*   **A `const` object is read-only.** Its properties cannot be assigned.
*   **A getter is `const`.** A getter that stores a value for the next call needs a `mutable` member.

## Recipes

### Notify about changes

```cpp
#include <functional>
#include <iostream>
#include <string>
#include "cpp_property.hpp"

class Model
{
public:
    std::function<void(const std::string&)> changed;

    std::string prop_auto(title) = "";
    prop_set(title)
    {
        if (field == value) return;
        field = std::move(value);
        if (changed) changed(field);
    }
};

int main()
{
    Model model;
    model.changed = [](const std::string& title) { std::cout << "title: " << title << '\n'; };
    model.title = "a";
    model.title = "a";
}
```

### Compute a value once

```cpp
#include <optional>
#include <string>
#include "cpp_property.hpp"

class Report
{
    mutable std::optional<std::string> summary_;

public:
    prop_get(summary) -> const auto&
    {
        if (!summary_) summary_ = "computed";
        return *summary_;
    }
};
```

### Format with `std::format`

```cpp
#include <iostream>
#include "cpp_property_format.hpp"

struct A
{
    double prop_auto(num) = 1.5;
};

int main() { std::cout << std::format("{:.2f}\n", A().num); }
```

### Read and write JSON

`cpp_property_yyjson.hpp` lets [cpp-yyjson](https://github.com/yosh-matsuda/cpp-yyjson) 2.8 or later convert classes with properties:

```cpp
#include <iostream>
#include <optional>
#include <stdexcept>
#include "cpp_property_yyjson.hpp"

struct Settings
{
    std::optional<int> prop_auto(threads) = {};
    prop_set(threads)
    {
        if (value && *value < 1) throw std::invalid_argument("threads must be positive");
        field = value;
    }
    bool prop_auto(verbose) = false;
};

int main()
{
    auto settings = yyjson::read<Settings>(R"({"threads": 4})");
    std::cout << yyjson::write(settings) << '\n';  // {"threads":4,"verbose":false}
}
```

*   A property is written as its value and read with its setter, which can throw. A property without a public setter can only be written.
*   `std::optional` works as in a field: the key can be absent, also with `yyjson::strict`. `null` means that it is absent and does not call the setter, and `yyjson::strict` rejects it.
*   `yyjson::read_into` and `yyjson::merge_into` also assign default values with the setters. A setter that rejects the default value of its property throws. `yyjson::read` does not have this step.
*   A property cannot be read if its type refers to text of the JSON, such as `std::string_view` or `std::vector<const char*>`. A structure with such a member compiles as the type of a property, but its text does not exist any more after `yyjson::read`.
*   The class must be an aggregate, as for the reflection of cpp-yyjson without properties: no constructors, private members or virtual functions.
*   Without the reflection of C++26, a class can have up to 100 members. A property that can have a setter and a property of `prop_get` count as two. The limit is lower for a small class: `8 * sizeof(A)`. For example, a class with nothing but five `prop_get` cannot be written.

### Write generic code

```cpp
#include "cpp_property.hpp"

template <typename T>
auto twice(const T& value)
{
    if constexpr (cpp_property::property_type<T>)
        return value() * 2;
    else
        return value * 2;
}
```

`cpp_property::value_t<T>` is the type of the value of a property.

## Reference

| Macro | Use |
| --- | --- |
| `type prop_auto(name) = value;` | property with its own field |
| `type prop_auto(name, get) = value;`<br>`type prop_auto(name, get, private set) = value;` | the same with limited accessors |
| `type prop_auto(name, get&) = value;` | the same without a setter, but the getter returns `type&` |
| `prop_get(name) { }`<br>`prop_get(name) -> type { }` | getter |
| `prop_set(name) { }`<br>`prop_set(name, parameter) { }` | setter |
| `prop_virtual_get(name) -> type { }`<br>`prop_virtual_set(name) { }`<br>`prop_virtual_set(name, parameter) { }` | virtual accessors, also with `= 0;` |
| `prop_override_get(name) { }`<br>`prop_override_get(name, type) { }`<br>`prop_override_set(name) { }`<br>`prop_override_set(name, parameter) { }` | overriding accessors |
| `Base::prop_call_get(name)`<br>`Base::prop_call_set(name, value)` | call of the accessors of a base class |
| `auto Class::prop_define_get(name) -> type { }`<br>`void Class::prop_define_set(name) { }`<br>`void Class::prop_define_set(name, parameter) { }` | definition outside of the class |

All names that start with `cpp_property_`, and the macros that end with `_`, are internal.

| Define before the first include | Effect |
| --- | --- |
| `CPP_PROPERTY_NO_SHORT_MACROS` | Only the long names exist: `CPP_PROPERTY_AUTO` for `prop_auto`, `CPP_PROPERTY_GET` for `prop_get`, and so on. Use it if another library has a function such as `prop_get` |
| `CPP_PROPERTY_EXPLICIT_OWNER` | Each class names itself with `prop_owner(Class);` before its first property, see [Design](docs/design.md#the-type-of-the-class) |

`CPP_PROPERTY_VERSION` is `20000` for version 2.0.0.

## Performance

*   `prop_get` takes no memory, and `prop_auto` takes the memory of its value. With MSVC, `prop_get` takes two bytes, and `prop_auto` takes one more byte plus alignment unless its accessors are limited.
*   Reading a property, writing a value to it and `+=` compile to the same instructions as a member function with GCC and Clang and `-O2`. Objects are copied and moved as often as with a member function.
*   In an unoptimized build, `o.x = o.x + 1` takes about twice the time of member functions.
*   An object with a setter is not trivially copyable, so the library cannot copy an array of objects with `memcpy`. Objects without setters remain trivially copyable.
*   The implicit move assignment of a class with setters is not `noexcept`. Declare it if a container needs it: `A& operator=(A&&) noexcept = default;`.
*   Each property takes 1 to 3 ms to compile.

Two assignments can have a cost, because the library has to tell them apart: `a = b` of objects with setters, and `a.x = b.x` of the same property of two objects.

| Compiler | Additional work |
| --- | --- |
| GCC 14 or later | none |
| GCC 13, Clang, MSVC | `a = b`: one write to a thread-local variable. `a.x = b.x`: one comparison if `b` is `const`. `a.x = b.x()` avoids it |

The same applies to a defaulted `a == b` and to `a.x == b.x` of classes with `prop_get`, also with the reflection of GCC 16.

[Design](docs/design.md) explains how this works.

## Limitations

*   **Order**: declare all `prop_set` of a property directly after its getter. In its class, a property whose getter has no type or `auto` can be used only in functions that follow it, and not in default member initializers. With such a getter, Clang also needs a type for a defaulted `operator<=>` of the class.
*   **Setters**: a property needs a getter. Friends cannot use a private setter, and derived classes need `prop_call_set` for a protected one.
*   **Templates**: if the base class depends on a template parameter, write the types of overriding accessors: `prop_override_get(name, T) { }` and `prop_override_set(name, T value) { }`.
*   **Own type**: a setter that takes an object of its own class needs a reference: `prop_set(parent, const Node& node)`.
*   **Places**: a property cannot be static, a local variable, or a member of a local class. A union cannot have properties.
*   **`prop_auto`**: the type cannot be an array, a reference, `const` or `volatile`. It cannot have a virtual setter; use a member variable with `prop_virtual_get` and `prop_virtual_set`. A pointer to a function or to an array needs an alias: `using Function = void (*)(int);`. If the conversion of a constant in braces is narrowing, write double braces: `std::complex<double> prop_auto(z) = {{1, 2}};`.
*   **Declarations**: declare one property at a time. `int prop_auto(a) = 0, b = 0;` compiles, but `b` would share the setter of `a`. `alignas` in front of a property has no effect with GCC. An attribute follows the name: `int prop_auto(x) [[deprecated]] = 0;`.
*   **`constexpr`**: only `prop_auto` without `prop_set` works in constant expressions. An object with any property can be `constinit`.
*   **Aggregates**: a property adds hidden members. Use designated initializers such as `A{.x = 1}`. `A{1, 2}` and structured bindings are not supported, even if they compile.
*   **Names**: `value` and `field` are parameters of the setter. Write `this->value` for a member with the same name: `value = value;` does nothing.
*   **Modules**: a module that exports a class with properties must also export the operators of the namespace `cpp_property::detail`, or users write `o.x()` as an operand.
*   **Copies in the class**: `auto copy(x);` in a `const` member function makes an unusable copy of the property. Write `auto copy = x();`.
*   **`std::expected`**: if the object is `const`, `other == o.x` is ambiguous for a property with `prop_get`, and for `prop_auto` if the types are different. Write `other == o.x()`.

[Design](docs/design.md#assignments) lists further details about the assignment of objects.

## Migration from 0.x

Version 2.0 replaces the class templates `property` and `auto_property` with macros.

| 0.x | 2.0 |
| --- | --- |
| `property<double, get_only> twice = get_val { return x_ * 2; };` | `prop_get(twice) { return x_ * 2; }` |
| `property<const T&, get_only> items = get_cref { return items_; };` | `prop_get(items) -> const auto& { return items_; }` |
| `property<const double&> x { get_cref { return x_; }, set_val { x_ = value; } };` | `prop_get(x) -> const double& { return x_; }`<br>`prop_set(x) { x_ = value; }` |
| `property<const double&> x { get_auto { x_ }, set_auto { x_ } };` | the same, or `double prop_auto(x) = 0;` |
| `auto_property<double> x { get, set, 3.14 };` | `double prop_auto(x) = 3.14;` |
| `import_cpp_property();` | not necessary |
| `cpp_property::property<T>` in generic code | `cpp_property::property_type` is a concept for all properties |

*   Classes with properties can be copied, so a copy constructor and an assignment operator that only copy the fields are not necessary any more. A property takes no memory besides its value.
*   A property can only be a class member. Local variables and accessors from existing callables are not supported.
*   Set-only properties are not supported. Use a member function.
*   An assignment returns the property instead of the assigned value.
*   Writing through a `const` object is a compile error. In 0.x, a function with a parameter `const A& a` could assign `a.x`.
*   A getter is a `const` member function. A member that it changes must be `mutable`.
*   The macros `get_val`, `set_val` and the like, which were in conflict with Boost, are gone. The order of the includes does not matter.
*   `operator&&` and `operator||` are no longer overloaded, so the built-in short-circuit evaluation applies.
*   The CMake options are now `CPP_PROPERTY_BUILD_TEST` and `CPP_PROPERTY_BUILD_BENCH`.

## Author

Yoshiki Matsuda ([@yosh-matsuda](https://github.com/yosh-matsuda))
