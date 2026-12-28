#include <gtest/gtest.h>
#include "odr.hpp"

TEST(CppPropertyOdr, SharedAcrossTranslationUnits)
{
    OdrHolder holder;
    set_values(holder, 42);
    EXPECT_EQ(holder.value(), 42);
    EXPECT_EQ(holder.auto_value(), 43);
}
