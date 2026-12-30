// Without friend injection and reflection, each class names itself.
#define CPP_PROPERTY_EXPLICIT_OWNER
#include <gtest/gtest.h>
#include <map>
#include <string>
#include "cpp_property.hpp"

namespace
{
    template <typename Key, typename Value>
    class Table
    {
        std::map<Key, Value> data_;

    public:
        prop_owner(Table<Key, Value>);

        prop_get(data)->const std::map<Key, Value>& { return data_; }
        prop_set(data) { data_ = std::move(value); }
        int prop_auto(version) = 1;
    };
}  // namespace

TEST(ExplicitOwner, GetAndSet)
{
    Table<int, std::string> table;
    table.data = {{1, "a"}};
    ++table.version;
    auto copy = table;
    copy.data = {};
    EXPECT_EQ("a", table.data->at(1));
    EXPECT_TRUE(copy.data->empty());
    EXPECT_EQ(2, copy.version());
}
