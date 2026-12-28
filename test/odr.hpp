#pragma once
#include "cpp_property.hpp"

// OdrHolder must have the same definition in odr_a.cpp and odr_b.cpp.
class OdrHolder
{
    int value_ = 0;

public:
    cpp_property::property<int> value{[this]() { return value_; }, [this](int v) { value_ = v; }};
    cpp_property::auto_property<int> auto_value{0};
};

void set_values(OdrHolder& holder, int value);
