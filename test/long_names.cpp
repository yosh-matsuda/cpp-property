// The short names of the macros can be disabled, so that another library can use them.
#define CPP_PROPERTY_NO_SHORT_MACROS
#include <gtest/gtest.h>
#include "cpp_property.hpp"

namespace
{
    int prop_get(int id) { return id + 1; }
    struct prop_set
    {
    };

    class Base
    {
        int id_ = 1;

    public:
        CPP_PROPERTY_OWNER(Base);  // has no effect without CPP_PROPERTY_EXPLICIT_OWNER
        virtual ~Base() = default;
        int CPP_PROPERTY_AUTO(level) = 1;
        CPP_PROPERTY_SET(level) { field = value * 2; }
        CPP_PROPERTY_GET(twice) { return id_ * 2; }
        CPP_PROPERTY_GET(outside)->int;
        CPP_PROPERTY_SET(outside);
        CPP_PROPERTY_VIRTUAL_GET(id)->int { return id_; }
        CPP_PROPERTY_VIRTUAL_SET(id) { id_ = value; }
    };
    auto Base::CPP_PROPERTY_DEFINE_GET(outside) -> int { return id_; }
    void Base::CPP_PROPERTY_DEFINE_SET(outside) { id_ = value; }

    class Derived : public Base
    {
    public:
        CPP_PROPERTY_OVERRIDE_GET(id) { return Base::CPP_PROPERTY_CALL_GET(id) + 1; }
        CPP_PROPERTY_OVERRIDE_SET(id) { Base::CPP_PROPERTY_CALL_SET(id, value * 10); }
    };
}  // namespace

TEST(LongNames, AllMacros)
{
    [[maybe_unused]] prop_set other;
    EXPECT_EQ(2, prop_get(1));
    Derived d;
    d.level = 3;
    EXPECT_EQ(6, d.level());
    d.outside = 5;
    EXPECT_EQ(5, d.outside());
    EXPECT_EQ(10, d.twice());
    d.id = 2;
    EXPECT_EQ(21, d.id());
}
