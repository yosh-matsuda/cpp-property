#pragma once
#include <string>
#include "cpp_property.hpp"

// OdrHolder must have the same definition in odr_a.cpp and odr_b.cpp.
class OdrHolder
{
    int number_ = 0;

public:
    prop_get(number)->const int& { return number_; }
    prop_set(number) { number_ = value; }

    std::string prop_auto(text) = "none";
    prop_set(text) { field = std::move(value); }
};

void set_values(OdrHolder& holder, int number);

// The property types are part of the signatures, so linking fails if they differ between the files.
int read_number(const decltype(OdrHolder::number)& property);
std::string read_text(const decltype(OdrHolder::text)& property);
