#include <gtest/gtest.h>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "cpp_property_yyjson.hpp"

// NOLINTBEGIN
// the reflection of Clang needs types with linkage
namespace yyjson_test
{
    enum class Mode
    {
        fast,
        exact
    };
    struct Outputs
    {
        std::optional<bool> prop_auto(sort) = {};
        int prop_auto(count) = 1;
    };
    struct Parameters
    {
        std::optional<int> prop_auto(num) = {};
        prop_set(num)
        {
            if (value && *value < 0) throw std::invalid_argument("num must be >= 0");
            field = value;
        }
        std::string prop_auto(name) = "a";
        std::vector<int> prop_auto(list) = {1, 2};
        std::map<std::string, double> prop_auto(map) = {};
        Mode prop_auto(mode) = Mode::exact;
        Outputs prop_auto(outputs) = {};
        Outputs plain = {};
        int member = 3;
    };
    struct Strict
    {
        int prop_auto(a) = 1;
        std::optional<int> prop_auto(b) = {};
    };
    struct Written
    {
        int prop_auto(fixed, get) = 1;
        std::shared_ptr<int> prop_auto(pointer) = std::make_shared<int>(2);
        prop_get(twice)->int { return fixed * 2; }
    };
    struct Counted : std::vector<int>
    {
        static inline int copies = 0;
        Counted() : std::vector<int>{1, 2} {}
        Counted(const Counted& other) : std::vector<int>(other) { ++copies; }
        Counted(Counted&&) = default;
        Counted& operator=(const Counted&) = default;
        Counted& operator=(Counted&&) = default;
    };
    struct Copied
    {
        Counted prop_auto(held) = {};
        prop_get(referred)->const Counted& { return held(); }
        prop_get(returned)->Counted { return held(); }
    };
    struct Texts
    {
        std::string_view prop_auto(text) = "";
    };
    struct TextList
    {
        std::vector<std::optional<std::string_view>> prop_auto(texts) = {};
    };
    struct DerivedTexts : std::vector<std::string_view>
    {
    };
    template <typename T>
    struct Holds
    {
        T prop_auto(value) = {};
    };
    template <typename>
    struct Tagged
    {
        int number = 1;
    };
    struct MoveOnlyElements
    {
        std::vector<std::unique_ptr<int>> elements = {};
        prop_get(view)->const std::vector<std::unique_ptr<int>>& { return elements; }
    };
    struct Checked
    {
        int prop_auto(level) = 1;
    };
    struct HoldsText
    {
        std::string_view text = "";
    };
    struct ReadOnly
    {
        int prop_auto(number, get) = 1;
    };
    struct Wrapper
    {
        Checked prop_auto(value) = {};
    };
    struct GetterOfChildren
    {
        int prop_auto(depth) = 0;
        prop_get(children)->std::vector<GetterOfChildren>
        {
            if (depth == 0) return {};
            GetterOfChildren child;
            child.depth = depth - 1;
            return {child};
        }
    };
    class Unreadable
    {
        int number_ = 1;

    public:
        int number() const { return number_; }
    };
    struct HoldsUnreadable
    {
        Unreadable prop_auto(value) = {};
    };
    struct Node
    {
        int prop_auto(id) = 0;
        std::vector<Node> prop_auto(children) = {};
    };
    struct Nullable
    {
        std::optional<yyjson::nullable<int>> prop_auto(value) = {};
    };
    // a getter that uses its buffer again for each object
    struct SharedBuffer
    {
        int id = 0;
        std::vector<SharedBuffer> nested = {};
        prop_get(children)->const std::vector<SharedBuffer>&
        {
            static std::vector<SharedBuffer> buffer;
            buffer = nested;
            return buffer;
        }
    };
    struct Arrays
    {
        char text[4] = {'a', 'b', 'c', 'd'};
        prop_get(copy)->const char (&)[4] { return text; }
        int matrix[2][2] = {{1, 2}, {3, 4}};
        prop_get(rows)->const int (&)[2][2] { return matrix; }
    };
    struct Checking
    {
        int prop_auto(x) = 1;
        prop_set(x)
        {
            ++calls;
            field = value;
        }
        int calls = 0;
    };
}  // namespace yyjson_test
using namespace yyjson_test;

template <>
inline constexpr auto yyjson::annotations<Checked> =
    yyjson::annotate(yyjson::field("level", yyjson::minimum(0), yyjson::rename("lv")));

template <>
inline constexpr auto yyjson::annotations<Wrapper> = yyjson::annotate(yyjson::transparent);

template <>
inline constexpr auto yyjson::annotations<SharedBuffer> = yyjson::annotate(yyjson::field("nested", yyjson::skip));

// yyjson::read would return references to destroyed text
static_assert(yyjson::writable<Texts> && !yyjson::readable<Texts> && !yyjson::readable<TextList>);
static_assert(!yyjson::readable<Holds<DerivedTexts>> && yyjson::readable<Holds<Tagged<std::string_view>>>);
static_assert(yyjson::readable<Node> && yyjson::readable<Parameters>);
#if !defined(_MSC_VER) || defined(__clang__)
static_assert(!yyjson::readable<HoldsUnreadable> && !yyjson::readable<Holds<ReadOnly>>);
#endif
// cpp-yyjson does not check a recursive type, and a property does not make its owner one
static_assert(!yyjson::castable<yyjson::reader::const_value_ref, ReadOnly>);
// cpp-yyjson needs the address to check the annotations of a field at compile time
static_assert(requires { &yyjson::caster<decltype(Strict::a)>::to_json; });

TEST(Yyjson, Write)
{
    Parameters p;
    EXPECT_EQ(
        R"({"name":"a","list":[1,2],"map":{},"mode":"exact","outputs":{"count":1},"plain":{"count":1},"member":3})",
        std::string(yyjson::write(p)));
    p.num = 4;
    p.map = {{"k", 0.5}};
    EXPECT_EQ(
        R"({"num":4,"name":"a","list":[1,2],"map":{"k":0.5},"mode":"exact","outputs":{"count":1},"plain":{"count":1},"member":3})",
        std::string(yyjson::write(p)));
    EXPECT_EQ(std::string(yyjson::write(p)), std::string(yyjson::object(p).write()));
    EXPECT_EQ(R"({"fixed":1,"pointer":2,"twice":2})", std::string(yyjson::write(Written())));
}

TEST(Yyjson, ReadCallsSetter)
{
    constexpr auto json = R"({"num":4,"list":[7],"map":{"k":1},"mode":"fast","outputs":{"sort":true},"member":5})";
    const auto p = yyjson::read<Parameters>(json);
    EXPECT_EQ(4, p.num);
    EXPECT_EQ("a", p.name);
    EXPECT_EQ(std::vector{7}, p.list);
    EXPECT_EQ(1, p.map->at("k"));
    EXPECT_EQ(Mode::fast, p.mode);
    EXPECT_EQ(true, p.outputs->sort);
    EXPECT_EQ(5, p.member);
    EXPECT_EQ(std::string(yyjson::write(p)), std::string(yyjson::write(yyjson::cast<Parameters>(yyjson::read(json)))));
    EXPECT_THROW((void)yyjson::read<Parameters>(R"({"num":-1})"), std::invalid_argument);
    EXPECT_THROW((void)yyjson::read<Parameters>(R"({"num":"x"})"), std::exception);

    Parameters target;
    target.num = 9;
    target.name = "changed";
    yyjson::read_into(R"({"num":2})", target);
    EXPECT_EQ(2, target.num);
    EXPECT_EQ("a", target.name);
}

TEST(Yyjson, Annotations)
{
    EXPECT_EQ(R"({"lv":1})", std::string(yyjson::write(Checked())));
    EXPECT_EQ(2, yyjson::read<Checked>(R"({"lv":2})").level);
    EXPECT_THROW((void)yyjson::read<Checked>(R"({"lv":-2})"), std::exception);
}

TEST(Yyjson, StrictReadsPropertiesAsFields)
{
    EXPECT_EQ(2, yyjson::read<Strict>(R"({"a":2,"b":3})", yyjson::strict).a);
    EXPECT_FALSE(yyjson::read<Strict>(R"({"a":2})", yyjson::strict).b.has_value());
    EXPECT_THROW((void)yyjson::read<Strict>(R"({"b":3})", yyjson::strict), std::exception);
    EXPECT_THROW((void)yyjson::read<Strict>(R"({"a":2,"b":null})", yyjson::strict), std::exception);
    EXPECT_FALSE(yyjson::read<Strict>(R"({"a":2,"b":null})").b.has_value());
    // the hidden members are no keys
    EXPECT_THROW((void)yyjson::read<Strict>(R"({"a":2,"cpp_property_mark_a":true})", yyjson::reject_unknown_keys),
                 std::exception);
}

TEST(Yyjson, WriteDoesNotCopyFields)
{
    const Copied c;
    Counted::copies = 0;
    EXPECT_EQ(R"({"held":[1,2],"referred":[1,2],"returned":[1,2]})", std::string(yyjson::write(c)));
    EXPECT_EQ(R"({"held":[1,2],"referred":[1,2],"returned":[1,2]})", std::string(yyjson::object(c).write()));
    // only `prop_auto` is written in place
    EXPECT_EQ(4, Counted::copies);
}

TEST(Yyjson, WriteReferencesOfGetters)
{
    const SharedBuffer tree{1, {{2, {}}, {3, {{4, {}}}}}};
    EXPECT_EQ(R"({"id":1,"children":[{"id":2,"children":[]},{"id":3,"children":[{"id":4,"children":[]}]}]})",
              std::string(yyjson::write(tree)));
    EXPECT_EQ(R"({"text":[97,98,99,100],"copy":[97,98,99,100],"matrix":[[1,2],[3,4]],"rows":[[1,2],[3,4]]})",
              std::string(yyjson::write(Arrays())));
    GetterOfChildren parent;
    parent.depth = 1;
    EXPECT_EQ(R"({"depth":1,"children":[{"depth":0,"children":[]}]})", std::string(yyjson::write(parent)));
    EXPECT_EQ(R"({"lv":1})", std::string(yyjson::object(Wrapper()).write()));
    MoveOnlyElements pointers;
    pointers.elements.push_back(std::make_unique<int>(1));
    EXPECT_EQ(R"({"elements":[1],"view":[1]})", std::string(yyjson::write(pointers)));
}

TEST(Yyjson, NullAsValue)
{
    EXPECT_EQ(R"({"value":null})",
              std::string(yyjson::write(yyjson::read<Nullable>(R"({"value":null})", yyjson::strict))));
    EXPECT_EQ("{}", std::string(yyjson::write(yyjson::read<Nullable>("{}", yyjson::strict))));
    const auto tree = R"({"id":1,"children":[{"id":2,"children":[]}]})";
    EXPECT_EQ(tree, std::string(yyjson::write(yyjson::read<Node>(tree))));
}

TEST(Yyjson, AssignmentAfterReadIntoCallsSetter)
{
    Checking target;
    yyjson::read_into(R"({"x":5})", target);
    const Checking other;
    target.calls = 0;
    target.x = other.x;
    EXPECT_EQ(1, target.calls);
}

#ifdef CPP_PROPERTY_YYJSON_FAIL
auto text_of_destroyed_json() { return yyjson::read<Holds<HoldsText>>(R"({"value":{"text":"a"}})"); }
#endif
// NOLINTEND
