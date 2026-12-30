#include "odr.hpp"

void set_values(OdrHolder& holder, int number)
{
    holder.number = number;
    holder.text = std::to_string(number + 1);
}

int read_number(const decltype(OdrHolder::number)& property) { return property; }
std::string read_text(const decltype(OdrHolder::text)& property) { return property; }
