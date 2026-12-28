#include "odr.hpp"

void set_values(OdrHolder& holder, int value)
{
    holder.value = value;
    holder.auto_value = value + 1;
}
