#include <gtest/gtest.h>
#include "odr.hpp"

TEST(CppPropertyOdr, SharedAcrossTranslationUnits)
{
    OdrHolder holder;
    set_values(holder, 42);
    EXPECT_EQ(42, holder.number());
    EXPECT_EQ(42, read_number(holder.number));
    EXPECT_EQ("43", read_text(holder.text));
}
