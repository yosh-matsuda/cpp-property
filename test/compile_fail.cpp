// Each CPP_PROPERTY_FAIL_CASE must fail to compile with the message that CMakeLists.txt expects.
#include <string>
#include "cpp_property.hpp"

class Owner
{
    int num_ = 0;

public:
    prop_get(read_only) { return num_; }
    prop_get(guarded)->int { return num_; }
    int prop_auto(guarded_auto) = 0;
    int prop_auto(number) = 0;
    int prop_auto(fixed, get) = 0;
    int prop_auto(limited, get, private set) = 0;

#if CPP_PROPERTY_FAIL_CASE == 8
    prop_get(modifying) { return ++num_; }
#elif CPP_PROPERTY_FAIL_CASE == 9
    static int prop_auto(shared) = 0;
#elif CPP_PROPERTY_FAIL_CASE == 10
    int copy_out()
    {
        auto copy = number;
        return copy();
    }
#elif CPP_PROPERTY_FAIL_CASE == 13
    // the property is used before its setter is declared
    auto use() -> decltype(guarded_auto = 0) { return guarded_auto = 0; }
#elif CPP_PROPERTY_FAIL_CASE == 14
    int copy_out() const
    {
        auto copy = guarded;
        return copy();
    }
#elif CPP_PROPERTY_FAIL_CASE == 15
    prop_get(untyped) { return num_; }
    prop_set(untyped) { num_ = value; }
#elif CPP_PROPERTY_FAIL_CASE == 16
    int prop_auto(misspelled, get, set) = 0;
#elif CPP_PROPERTY_FAIL_CASE == 17
    int prop_auto(both, get) = 0;
    prop_set(both) { field = value; }
#elif CPP_PROPERTY_FAIL_CASE == 21
    int prop_get(front) { return num_; }
#elif CPP_PROPERTY_FAIL_CASE == 22
    int prop_auto(virtual_auto) = 0;
    prop_virtual_set(virtual_auto) { field = value; }
#elif CPP_PROPERTY_FAIL_CASE == 23
    const int prop_auto(constant_type, get) = 0;
#elif CPP_PROPERTY_FAIL_CASE == 24
    int prop_auto(reference_and_setter, get&, private set) = 0;
#elif CPP_PROPERTY_FAIL_CASE == 25
    int prop_auto(misspelled, get set) = 0;
#elif CPP_PROPERTY_FAIL_CASE == 26
    int prop_auto(misspelled, get, private init) = 0;
#elif CPP_PROPERTY_FAIL_CASE == 27
    int prop_auto(two_parameters) = 0;
    prop_set(two_parameters, int index, int new_value) { field = index + new_value; }
#elif CPP_PROPERTY_FAIL_CASE == 30
    prop_set(without_getter) { num_ = value; }
#elif CPP_PROPERTY_FAIL_CASE == 18
    prop_get(nothing) { static_cast<void>(num_); }
    void use() const { nothing(); }
#endif
#if CPP_PROPERTY_FAIL_CASE == 32
    std::string prop_auto(text) = "";
    prop_set(text, const char* new_text) { field = new_text; }
    void copy_text(const Owner& other) { text = other.text; }
#endif

private:
    prop_set(guarded) { num_ = value; }
    prop_set(guarded_auto) { field = value; }
};

#if CPP_PROPERTY_FAIL_CASE == 29
struct Derived : Owner
{
    prop_set(guarded) { static_cast<void>(value); }
};
#elif CPP_PROPERTY_FAIL_CASE == 31
struct Derived : Owner
{
    prop_override_get(misspelled) { return 1; }
};
#endif

int main()
{
    Owner owner;
    const Owner constant;
    static_cast<void>(owner);
    static_cast<void>(constant);
#if CPP_PROPERTY_FAIL_CASE == 1
    owner.read_only = 1;
#elif CPP_PROPERTY_FAIL_CASE == 2
    owner.read_only += 1;
#elif CPP_PROPERTY_FAIL_CASE == 3
    owner.guarded = 1;
#elif CPP_PROPERTY_FAIL_CASE == 4
    owner.guarded_auto = 1;
#elif CPP_PROPERTY_FAIL_CASE == 5
    owner.number = std::string();
#elif CPP_PROPERTY_FAIL_CASE == 6
    constant.number = 1;
#elif CPP_PROPERTY_FAIL_CASE == 7
    auto copy = owner.read_only;
#elif CPP_PROPERTY_FAIL_CASE == 11
    owner.read_only = constant.read_only;
#elif CPP_PROPERTY_FAIL_CASE == 12
    owner.guarded = constant.guarded;
#elif CPP_PROPERTY_FAIL_CASE == 19
    owner.fixed = 1;
#elif CPP_PROPERTY_FAIL_CASE == 20
    owner.limited = 1;
#elif CPP_PROPERTY_FAIL_CASE == 28
    owner.number(1);
#endif
}
