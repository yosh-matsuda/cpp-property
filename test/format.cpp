#include <gtest/gtest.h>
#include <string>
#include "cpp_property_format.hpp"

namespace
{
    struct Unformattable
    {
    };
    struct Custom
    {
        int num = 42;
    };

    class Values
    {
        double num_ = 1.5;

    public:
        prop_get(num)->double { return num_; }
        std::string prop_auto(text) = "abc";
        Custom prop_auto(custom) = {};
        Unformattable prop_auto(unformattable) = {};
    };
}  // namespace

template <>
struct std::formatter<Custom, char>
{
    constexpr auto parse(std::format_parse_context& context) { return context.begin(); }
    auto format(const Custom& custom, std::format_context& context) const
    {
        return std::format_to(context.out(), "{}", custom.num);
    }
};

TEST(Format, FormatsLikeTheValue)
{
    Values v;
    EXPECT_EQ("1.50 abc  ", std::format("{:.2f} {:5}", v.num, v.text));
    EXPECT_EQ("42", std::format("{}", v.custom));
    Values other;
    EXPECT_EQ("abc", std::format("{}", other.text = v.text));
#if defined(__cpp_lib_format_ranges)
    // the query must not be a hard error
    static_assert(std::formattable<decltype(v.custom), char> == std::formattable<Custom, char>);
    static_assert(!std::formattable<decltype(v.unformattable), char>);
#endif
}
