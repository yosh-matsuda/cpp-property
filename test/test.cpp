// first, to check that the header includes everything that it needs
#include "cpp_property.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <valarray>
#include <vector>

// NOLINTBEGIN
namespace
{
    template <typename T>
    concept modifiable = requires(T& p) { p += 1; } || requires(T& p) { ++p; };

    template <typename T>
    concept modifiable_by_increment = requires(T& p) { ++p; };
    template <typename T>
    concept appendable = requires(T& p) { p += "x"; };
    template <typename T>
    concept iterable = requires(T& p) { p.begin(); };
    template <typename T>
    concept assignable_in_place = requires(T& p) { *p.operator->() = 1; };

    struct Item
    {
        int num = 2;
    };

    class Values
    {
        double num_ = 1;
        int bits_ = 0b1000;
        int limit_ = 10;
        bool flag_ = false;
        std::string text_ = "text";
        std::vector<int> list_ = {1, 2, 3};
        std::optional<Item> opt_ = Item();
        std::optional<int> opt_int_;
        std::optional<bool> opt_flag_ = false;
        std::shared_ptr<Item> ptr_;
        std::unique_ptr<int> unique_;

    public:
        mutable int num_reads = 0;

        // uses before the declarations
        Values() = default;
        explicit Values(double value) { num = value; }
        double doubled() const { return num * 2; }

        prop_get(num)->const double&
        {
            ++num_reads;
            return num_;
        }
        prop_set(num)
        {
            if (value < 0) throw std::invalid_argument("value must be >= 0");
            if (value == num_) return;
            num_ = value;
        }
        prop_get(squared)->double { return num_ * num_; }
        prop_get(bits)->const int& { return bits_; }
        prop_set(bits) { bits_ = value; }
        prop_get(flag)->bool { return flag_; }
        prop_set(flag) { flag_ = value; }
        prop_get(text)->const std::string& { return text_; }
        prop_set(text) { text_ = std::move(value); }
        prop_get(list)->const std::vector<int>& { return list_; }
        prop_set(list) { list_ = std::move(value); }
        prop_get(list_copy)->std::vector<int> { return list_; }
        prop_get(list_view)->std::span<const int> { return list_; }
        prop_get(flags_copy)->std::vector<bool> { return {true, false}; }
        prop_get(opt)->const std::optional<Item>& { return opt_; }
        prop_set(opt) { opt_ = value; }
        prop_get(opt_int)->const std::optional<int>& { return opt_int_; }
        prop_set(opt_int) { opt_int_ = value; }
        prop_get(opt_flag)->const std::optional<bool>& { return opt_flag_; }
        prop_get(ptr)->const std::shared_ptr<Item>& { return ptr_; }
        prop_set(ptr) { ptr_ = std::move(value); }
        prop_get(raw)->const Item* { return ptr_.get(); }
        prop_get(new_unique)->std::unique_ptr<int> { return std::make_unique<int>(3); }
        prop_get(unique)->const std::unique_ptr<int>& { return unique_; }
        prop_set(unique) { unique_ = std::move(value); }
        prop_get(map)->std::map<int, int> { return {{1, 10}}; }

        // the setter of prop_auto uses another member
        int prop_auto(clamped) = 0;
        prop_set(clamped) { field = std::min(value, limit_); }
    };

    struct Automatic
    {
        int prop_auto(number) = 5;
        std::string prop_auto(text) = "none";
        std::vector<int> prop_auto(list) = {};
        std::map<int, int> prop_auto(map) = {{3, 4}};
        std::vector<std::string> prop_auto(words) = {"a", "b"};
        std::optional<int> prop_auto(opt) = {};
        std::unique_ptr<int> prop_auto(unique) = {};
        int* prop_auto(pointer) = nullptr;
        const char* prop_auto(literal) = "abc";
    };
    struct Trivial
    {
        int prop_auto(a) = 1;
        double prop_auto(b) = 2;
    };

    class Counter
    {
        double x_ = 3;

    public:
        int prop_auto(count) = 0;
        prop_get(x)->const double& { return x_; }

        void hit()
        {
            ++count;
            count += 1;
            count++;
            x = 4;
            x += 1;
        }

    private:
        prop_set(count) { field = value; }
        prop_set(x) { x_ = value; }
    };

    struct Overloaded
    {
        std::string name_ = "x";
        prop_get(name)->const std::string& { return name_; }
        prop_set(name, std::string_view text) { name_ = text; }
        prop_set(name, int number) { name_ = std::to_string(number); }
    };

    template <typename T>
    class Generic
    {
        T value_ = {};

    public:
        prop_get(content)->const T& { return value_; }
        prop_set(content) { value_ = std::move(value); }
        prop_get(read_only)->T { return value_; }
        T prop_auto(automatic) = {};
    };

    struct GetOnlyOverride : Overloaded
    {
        int id_ = 0;
        virtual ~GetOnlyOverride() = default;
        prop_virtual_get(id)->int { return id_; }
        prop_virtual_set(id) { id_ = value; }
    };
    struct GetOnlyOverridden : GetOnlyOverride
    {
        prop_override_get(id) { return id_ + 1; }
    };

    // counts the calls of its setters
    struct Counted
    {
        int calls = 0;
        int limit = 10;
        double x_ = 1;
        std::unique_ptr<int> unique_;

        prop_get(x)->const double& { return x_; }
        prop_set(x)
        {
            ++calls;
            x_ = std::min<double>(value, limit);
        }
        int prop_auto(level) = 1;
        prop_set(level)
        {
            ++calls;
            field = std::min(value, limit);
        }
        prop_get(unique)->const std::unique_ptr<int>& { return unique_; }
        prop_set(unique) { unique_ = std::move(value); }

        void take(const Counted& other)
        {
            x = other.x;
            level = other.level;
        }
    };
    struct CopyableCounted
    {
        static inline int calls = 0;
        double x_ = 1;
        prop_get(x)->const double& { return x_; }
        prop_set(x)
        {
            ++calls;
            x_ = value;
        }
        std::string prop_auto(text) = "a";
        prop_set(text)
        {
            ++calls;
            field = std::move(value);
        }
        bool operator==(const CopyableCounted&) const = default;
    };
    struct Nested : CopyableCounted
    {
        CopyableCounted member;
        CopyableCounted array[2];
        // this setter assigns another owner
        prop_get(inner)->const CopyableCounted& { return member; }
        prop_set(inner)
        {
            ++calls;
            member = value;
        }
    };
    struct ReadOnly
    {
        int x_ = 1;
        prop_get(x)->int { return x_; }
    };
    struct UserAssignment
    {
        int calls = 0;
        int x_ = 1;
        UserAssignment() = default;
        UserAssignment(const UserAssignment&) = default;
        UserAssignment& operator=(const UserAssignment& other)
        {
            x = other.x;
            return *this;
        }
        prop_get(x)->int { return x_; }
        prop_set(x)
        {
            ++calls;
            x_ = value;
        }
    };

    struct MixedAssignments
    {
        int calls = 0;
        int x_ = 1;
        MixedAssignments() = default;
        MixedAssignments(const MixedAssignments&) = default;
        MixedAssignments& operator=(MixedAssignments&&) = default;
        MixedAssignments& operator=(const MixedAssignments& other)
        {
            x = other.x;
            return *this;
        }
        prop_get(x)->int { return x_; }
        prop_set(x)
        {
            ++calls;
            x_ = value;
        }
    };
    template <typename T>
    struct DefaultedLater
    {
        int calls = 0;
        T prop_auto(x) = {};
        prop_set(x)
        {
            ++calls;
            field = std::move(value);
        }
        DefaultedLater() = default;
        DefaultedLater(const DefaultedLater&) = default;
        DefaultedLater& operator=(const DefaultedLater&);
    };
    template <typename T>
    DefaultedLater<T>& DefaultedLater<T>::operator=(const DefaultedLater&) = default;
    struct Assigner
    {
        UserAssignment owner;
        Assigner& operator=(const Assigner& other)
        {
            owner.x = other.owner.x;
            return *this;
        }
    };

    // the assignments are inside of defaulted special member functions, but a person has written them
    struct InitializedByAssignment
    {
        static inline int calls = 0;
        static const InitializedByAssignment* source;
        int x_ = 1;
        prop_get(x)->int { return x_; }
        prop_set(x)
        {
            ++calls;
            x_ = value;
        }
        int copied = source == nullptr ? 0 : (x = source->x)();
    };
    const InitializedByAssignment* InitializedByAssignment::source = nullptr;

    // the setter does not assign the field, which cannot be assigned
    struct Constant
    {
        const int id = 0;
    };
    struct NotAssignable
    {
        int calls = 0;
        Constant prop_auto(constant) = {};
        prop_set(constant) { calls += 1 + value.id; }
    };
    struct MoveOnly
    {
        int calls = 0;
        std::unique_ptr<int> prop_auto(unique) = {};
        prop_set(unique)
        {
            ++calls;
            field = std::move(value);
        }
    };
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wignored-qualifiers"
#endif
    struct ConstResult
    {
        int calls = 0;
        int x_ = 1;
        prop_get(x)->const int { return x_; }
        prop_set(x, int&& new_x)
        {
            ++calls;
            x_ = new_x;
        }
    };
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    struct SelfReference
    {
        int calls = 0;
        int number = 0;
        SelfReference* next = nullptr;
        prop_get(target)->const SelfReference& { return *next; }
        prop_set(target, const SelfReference& other)
        {
            ++calls;
            next->number = other.number;
        }
    };
    struct View
    {
        int* pointer;
        prop_get(number)->int { return *pointer; }
        prop_set(number) { *pointer = value; }
    };
    struct WithArray
    {
        int array_[2][2] = {{1, 2}, {3, 4}};
        using Array = int[2][2];
        prop_get(array)->const Array& { return array_; }
        bool operator==(const WithArray&) const = default;
    };
    struct IncomparableArray
    {
        Item array_[2];
        using Array = Item[2];
        prop_get(array)->const Array& { return array_; }
    };
    struct ReferenceElement
    {
        using value_type = int&;
    };
    struct UnusualElements
    {
        ReferenceElement prop_auto(reference) = {};
#if defined(__cpp_lib_expected)
        std::expected<void, int> prop_auto(expected) = {};
#endif
    };
    template <typename T>
    struct GenericBase
    {
        virtual ~GenericBase() = default;
        prop_virtual_get(id)->T = 0;
        prop_virtual_set(id) = 0;
    };
    template <typename T>
    struct GenericDerived : GenericBase<T>
    {
        T id_ = {};
        prop_override_get(id, T) { return id_; }
        prop_override_set(id, T new_id) { id_ = new_id; }
    };

    // prop_auto with limited accessors
    class Limited
    {
    public:
        int prop_auto(id, get) = 7;
        int prop_auto(hits, get, private set) = 0;
        std::vector<int> prop_auto(items, get, private set) = {1, 2};

        Limited() = default;
        explicit Limited(int number) : id(number) {}
        void hit()
        {
            ++hits;
            hits += 2;
            hits = hits + 1;
            items = {4, 5, 6};
        }
    };
    struct LimitedAggregate
    {
        int prop_auto(x, get) = 1;
        int prop_auto(y, get, private set) = 2;
    };
    template <typename T>
    concept limited_is_writable = requires(T& o) { o.id = 1; } || requires(T& o, const T& c) { o.id = c.id; } ||
                                  requires(T& o) { o.hits = 1; } || requires(T& o) { ++o.hits; } ||
                                  requires(T& o) { o.hits += 1; } || requires(T& o, const T& c) { o.hits = c.hits; } ||
                                  requires(T& o) { o.items->clear(); } || requires(T& o) { o.items[0] = 1; };

    // getters without a type
    struct Deduced
    {
        double width = 2;
        double height = 3;
        std::string name_ = "abc";
        std::vector<int> items_ = {1, 2, 3};
        std::shared_ptr<int> pointer_ = std::make_shared<int>(4);

        prop_get(area) { return width * height; }
        prop_get(name) { return name_; }
        prop_get(items)->const auto& { return items_; }
        prop_get(first)->decltype(auto) { return items_[0]; }
        prop_get(count) { return static_cast<int>(items_.size()); }
        prop_get(kind)
        {
            if (width > height) return 'w';
            return 'h';
        }
        prop_get(is_wide) { return width > height; }
        prop_get(pointer) { return pointer_; }
        prop_get(even)
        {
            return items_ | std::views::filter([](int i) { return i % 2 == 0; });
        }
        prop_get(twice) { return area * 2; }
        double sum() const { return area + width; }
    };
    template <typename T>
    struct GenericDeduced
    {
        T value_ = {};
        prop_get(copy) { return value_; }
        prop_get(content)->const T& { return value_; }
        prop_set(content) { value_ = std::move(value); }
    };

    // accessors that are defined outside of the class
    class Declared
    {
        double x_ = 0;
        std::string text_;

    public:
        prop_get(x)->const double&;
        prop_set(x);
        int prop_auto(level) = 1;
        prop_set(level);
        prop_get(text)->const std::string&;
        prop_set(text, std::string_view new_text);
        prop_virtual_get(id)->int;
        virtual ~Declared() = default;
    };
    auto Declared::prop_define_get(x) -> const double& { return x_; }
    void Declared::prop_define_set(x) { x_ = value; }
    void Declared::prop_define_set(level) { field = std::min(value, 10); }
    auto Declared::prop_define_get(text) -> const std::string& { return text_; }
    void Declared::prop_define_set(text, std::string_view new_text) { text_ = new_text; }
    auto Declared::prop_define_get(id) -> int { return 9; }

    struct Slider
    {
        int position_ = 1;
        virtual ~Slider() = default;
        prop_virtual_get(position)->int { return position_; }
        prop_virtual_set(position) { position_ = value; }
    };
    struct SnappingSlider : Slider
    {
        prop_override_get(position) { return Slider::prop_call_get(position) + 1; }
        prop_override_set(position) { Slider::prop_call_set(position, value / 10 * 10); }
    };
    // like a member function, a getter overrides the one of the base class without `override`
    struct ImplicitSlider : Slider
    {
        prop_get(position)->int { return 5; }
    };
    struct HidingSlider : Slider
    {
        int prop_auto(position) = 7;
    };

    enum Direction
    {
        north = 0,
        south = 2
    };
    struct SpecialItem : Item
    {
        int extra = 3;
    };
    struct Convertible
    {
        SpecialItem item_;
        SpecialItem* pointer_ = &item_;
        int array_[3] = {1, 2, 3};
        std::wstring wide_ = L"wide";
        volatile int register_ = 5;
        std::shared_ptr<std::string> shared_ = std::make_shared<std::string>(40, 'a');

        prop_get(item)->const auto& { return item_; }
        prop_get(pointer) { return pointer_; }
        prop_get(array)->const auto& { return array_; }
        prop_get(direction) { return south; }
        prop_get(wide)->const auto& { return wide_; }
        prop_get(status)->const volatile int& { return register_; }
        prop_get(shared) { return shared_; }
    };
    struct Handle
    {
        int* pointer;
        operator int*() const { return pointer; }  // NOLINT
    };
    [[maybe_unused]] int overload(int*) { return 1; }
    [[maybe_unused]] int overload(const int*) { return 2; }
    [[maybe_unused]] int overload(const char*) { return 3; }
    [[maybe_unused]] int overload(const void*) { return 4; }
    [[maybe_unused]] int overload(const SpecialItem&) { return 5; }
    [[maybe_unused]] int overload(const Item&) { return 6; }
    [[maybe_unused]] int overload(Direction) { return 7; }
    [[maybe_unused]] int overload(int) { return 8; }
    [[maybe_unused]] int overload(const Handle&) { return 9; }
    struct Overloads
    {
        int number_ = 1;
        int* pointer_ = &number_;
        SpecialItem item_;
        Handle handle_{&number_};

        prop_get(pointer)->const auto& { return pointer_; }
        prop_get(constant)->const int* { return pointer_; }
        prop_get(text) { return "text"; }
        prop_get(object)->const void* { return this; }
        prop_get(item)->const auto& { return item_; }
        prop_get(item_value) { return item_; }
        prop_get(direction) { return south; }
        prop_get(handle) { return handle_; }
    };
    class WriteThroughReference
    {
        mutable int number_ = 1;

    public:
        prop_get(read_only)->int& { return number_; }
        prop_get(guarded)->int& { return number_; }
        prop_get(open)->int& { return number_; }
        prop_set(open) { number_ = value; }

    private:
        prop_set(guarded) { number_ = value; }
    };
    struct MutableContent
    {
        mutable std::vector<int> list_ = {1};
        prop_get(list)->std::vector<int>& { return list_; }
    };
    struct AccessorCalls
    {
        int number_ = 1;
        mutable int gets = 0;
        int sets = 0;
        prop_get(number)->int
        {
            ++gets;
            return number_;
        }
        prop_set(number)
        {
            ++sets;
            number_ = value;
        }
    };
    enum class Scoped
    {
        first = 1,
        second = 2
    };
    struct Enumerations
    {
        int prop_auto(field) = 2;
        prop_get(number) { return 2; }
        prop_get(scoped) { return Scoped::second; }
    };
    struct Total
    {
        int number = 1;
        Total& operator+=(int n)
        {
            number += n;
            return *this;
        }
        Total& operator++() { return *this += 1; }
    };
    struct Cents
    {
        int count = 0;
        Cents& operator++()
        {
            ++count;
            return *this;
        }
        [[maybe_unused]] friend Cents operator+(Cents left, int dollars) { return {left.count + 100 * dollars}; }
    };
    struct Projected
    {
        int prop_auto(id) = 0;
        std::string name_;
        prop_get(name)->const auto& { return name_; }
        prop_get(twice) { return id * 2; }
    };
    struct CopyOnly
    {
        CopyOnly() = default;
        CopyOnly(const CopyOnly&) = default;
        CopyOnly(CopyOnly&&) = delete;
    };
    struct Temporaries
    {
        std::unique_ptr<int> prop_auto(kept, get);
        CopyOnly prop_auto(copy_only, get);
        std::vector<int> prop_auto(list) = {1, 2, 3};
        std::string prop_auto(text, get) = std::string(40, 'a');
        std::unique_ptr<int> prop_auto(pointer) = std::make_unique<int>(7);
        std::string prop_auto(checked) = "checked";
        prop_set(checked) { field = std::move(value); }
    };
    struct AcceptedValues
    {
        int sets = 0;
        std::string text_;
        std::string prop_auto(plain) = "";
        std::string prop_auto(checked) = "";
        prop_set(checked)
        {
            ++sets;
            field = std::move(value);
        }
        prop_get(computed)->const std::string& { return text_; }
        prop_set(computed)
        {
            ++sets;
            text_ = std::move(value);
        }
    };
    struct WithoutAddress
    {
        struct Bits
        {
            unsigned low : 3;
        } bits{};
        static const int constant = 4;
    };
    int twice(int number) { return number * 2; }
    struct Greedy
    {
        int conversions = 0;
        Greedy() = default;
        Greedy(const Greedy&) = default;
        template <typename T>
        Greedy(const T&) : conversions(1)  // NOLINT
        {
        }
    };
    using Function = int (*)(int);
    template <typename T>
    concept callable_directly = requires(T& f) { f(1); };
    template <typename T>
    concept has_subscript = requires(T& p) { p[1]; };
    struct Callables
    {
        std::function<int(int)> prop_auto(function) = twice;
        Function prop_auto(pointer) = twice;
        Greedy prop_auto(greedy) = Greedy{};
        prop_get(computed) { return &twice; }
    };
    class NoexceptBase
    {
    protected:
        int x_ = 1;

    public:
        virtual ~NoexceptBase() = default;
        prop_virtual_get(x) noexcept -> int { return x_; }
        prop_virtual_set(x) noexcept { x_ = value; }
    };
    class NoexceptDerived : public NoexceptBase
    {
    public:
        prop_override_get(x) { return x_ * 2; }
        prop_override_set(x) { x_ = value; }
    };
    struct ConstantInitialized
    {
        int x_ = 0;
        prop_get(x)->int { return x_; }
    };
    struct ReturnedRange
    {
        mutable int calls = 0;
        prop_get(list)
        {
            ++calls;
            return std::vector<int>{1, 2, 3};
        }
        prop_get(map) { return std::map<std::string, std::string>{{"a", "b"}, {"c", "d"}}; }
        prop_get(flags) { return std::vector<bool>{true, false}; }
    };
    struct SmartPointers
    {
        std::vector<int> list_;
        std::shared_ptr<SpecialItem> prop_auto(field) = std::make_shared<SpecialItem>();
        prop_get(computed) { return std::make_shared<SpecialItem>(); }
        prop_get(view) { return std::span<int>(); }
    };
    struct Optionals
    {
        std::optional<std::string> prop_auto(text) = {};
        prop_get(computed) { return std::optional<int>(); }
    };
    struct Color
    {
        int red = 0;
        int green = 0;
        int blue = 0;
    };
    struct Braces
    {
        Color prop_auto(color) = {1, 2, 3};
        std::pair<int, std::string> prop_auto(pair) = {1, "a"};
        std::vector<int> prop_auto(list) = {5, 6};
        std::array<int, 2> prop_auto(fixed, get) = {4, 5};
        std::string prop_auto(text) = std::string(3, 'b');
    };
    struct UseBeforeDeclaration
    {
        explicit UseBeforeDeclaration(double number) { limit = number; }
        void add(double number)
        {
            limit += number;
            ++limit;
            --limit;
        }
        double prop_auto(limit) = 0;
        prop_set(limit) { field = value < 0 ? 0 : value; }
    };
    template <typename T>
    struct Vector
    {
        T prop_auto(x) = 0;
        prop_get(opposite) { return Vector{.x = -x}; }
        bool operator==(const Vector&) const = default;
    };
    class ReadOnlyFirst
    {
        double x_ = 0;

    public:
        int sets = 0;
        prop_get(twice) { return x_ * 2; }
        prop_get(x)->double { return x_; }
        prop_set(x)
        {
            ++sets;
            x_ = value;
        }
    };
    class PlainFirst
    {
        double x_ = 0;

    public:
        int sets = 0;
        int prop_auto(level) = 1;
        prop_get(x)->double { return x_; }
        prop_set(x)
        {
            ++sets;
            x_ = value;
        }
    };
    struct GreedyOperand
    {
        int number = 1;
        template <typename T>
        friend GreedyOperand operator+(const GreedyOperand& left, const T& right)
        {
            if constexpr (std::same_as<T, GreedyOperand>)
                return {left.number + right.number};
            else
                return {-1};
        }
    };
    struct Token
    {
        Token() = default;
        Token(const Token&) = delete;
    };
    struct TokenCount
    {
        int count = 0;
        TokenCount& operator+=(Token)
        {
            ++count;
            return *this;
        }
    };
    // the result of int + Term, which also converts to int
    struct Sum
    {
        operator int() const { return 1; }
    };
    struct Term
    {
        friend Sum operator+(int, Term) { return {}; }
    };
    struct Compound
    {
        std::valarray<double> velocity_ = {1, 2};
        double last = 0;
        prop_get(velocity)->std::valarray<double> { return velocity_; }
        prop_set(velocity) { velocity_ = value; }
        prop_get(number)->int { return 5; }
        prop_set(number, double new_number) { last = new_number; }
        prop_get(offset)->std::valarray<double> { return {10, 20}; }
        prop_get(token)->Token { return {}; }
        TokenCount prop_auto(tokens) = TokenCount{};
        prop_get(narrow)->short { return 32767; }
        prop_set(narrow, int n) { last = n; }
        prop_set(narrow, double n) { last = -n; }
        prop_get(chosen)->int { return 10; }
        prop_set(chosen, Sum) { last = 1; }
        GreedyOperand prop_auto(greedy) = GreedyOperand{};
        prop_set(greedy) { field = value; }
        std::atomic<int> prop_auto(atomic) = 0;
        std::optional<int> prop_auto(optional, get&) = 5;
        std::atomic<int> prop_auto(owned, get, private set) = 0;
        int next() { return owned++; }
        int previous() { return owned--; }

    private:
        prop_set(chosen, int) { last = 2; }
    };
    struct WithoutBinaryOperator
    {
        int sets = 0;
        Total prop_auto(total) = Total{};
        Total prop_auto(checked) = Total{.number = 0};
        prop_set(checked)
        {
            ++sets;
            field = value;
        }
        std::string prop_auto(text) = "a";
        prop_set(text) { field = std::move(value); }
        Cents prop_auto(cents) = Cents{};
        prop_set(cents) { field = value; }
    };
    struct ComputedMembers
    {
        static inline int calls = 0;
        prop_get(negative)->int
        {
            ++calls;
            return -x;
        }
        int prop_auto(x) = 0;
        prop_get(half)->double
        {
            ++calls;
            return x / 2.0;
        }
        prop_set(half) { x = static_cast<int>(value * 2); }
        prop_get(not_a_number)->double { return std::numeric_limits<double>::quiet_NaN(); }
        bool equals(const ComputedMembers& other) const { return x == other.x && negative == other.negative; }
        bool operator==(const ComputedMembers&) const = default;
        std::partial_ordering operator<=>(const ComputedMembers&) const = default;
    };
    struct DerivedComputedMembers : ComputedMembers
    {
        // a getter that returns the class itself
        prop_get(twin)->DerivedComputedMembers { return *this; }
        prop_get(address)->const void* { return this; }
        bool operator==(const DerivedComputedMembers&) const = default;
    };
    template <typename T>
    struct ComparedInConstraint
    {
        static inline int calls = 0;
        prop_get(number)->T
        {
            ++calls;
            return T();
        }
        bool operator==(const ComparedInConstraint& other) const = default;
    };
    struct CallOrder
    {
        static inline std::vector<int> calls;
        int id = 0;
        prop_get(number)->int
        {
            calls.push_back(id);
            return id;
        }
    };
    struct TrivialByReference
    {
        int prop_auto(number, get&) = 1;
    };
    struct ByReference
    {
        std::vector<int> prop_auto(list, get&) = { 1, 2 };
        std::map<std::string, int> prop_auto(map, get&) = {};
        std::optional<int> prop_auto(opt, get&) = 1;
        std::string prop_auto(text, get&) = "a";
        int prop_auto(number, get&) = 1;
    };
    template <typename T>
    concept content_is_writable =
        requires(T& p) { p->clear(); } || requires(T& p) { p[0] = 1; } || requires(T& p) { *p.begin() = 1; };
    template <typename T>
    concept extractable = requires(std::istream& stream, T& value) { stream >> value; };

    struct ComparableDeduced
    {
        int x_ = 1;
        std::string name_ = "a";
        prop_get(x) { return x_; }
        prop_get(name)->const auto& { return name_; }
        bool operator==(const ComparableDeduced&) const = default;
    };
    class ProtectedBase
    {
    protected:
        int x_ = 1;
        virtual ~ProtectedBase() = default;
        prop_virtual_get(x)->int { return x_; }
        prop_virtual_set(x) { x_ = value; }

    public:
        int read() const { return x; }
        void write(int number) { x = number; }
    };
    class ProtectedDerived : public ProtectedBase
    {
    protected:
        prop_override_get(x) { return x_ + 10; }
        prop_override_set(x) { ProtectedBase::prop_call_set(x, value * 2); }
    };
    struct MutableReference
    {
        int calls = 0;
        int* target;
        prop_get(number)->int& { return *target; }
        prop_set(number)
        {
            ++calls;
            *target = value * 10;
        }
    };
    struct LimitedValues
    {
        std::optional<int> prop_auto(opt, get) = {};
        std::string prop_auto(text, get, private set) = "a";
        void append() { text += std::string_view("b"); }
    };

    // each class has members of all kinds, and the derived classes begin with a property
    struct Layout1
    {
        int a_ = 1;
        prop_get(a) { return a_; }
        int prop_auto(b) = 2;
        int prop_auto(c, get) = 3;
    };
    struct Layout2 : Layout1
    {
        int prop_auto(d) = 4;
        prop_get(e)->const int& { return e_; }
        prop_set(e) { e_ = value; }
        int e_ = 5;
    };
    struct Layout3 : Layout2
    {
        prop_get(f)->const int& { return f_; }
        int f_ = 6;
        int prop_auto(g, get, private set) = 7;
    };
    struct Layout4 : Layout3
    {
        int prop_auto(h, get) = 8;
        double prop_auto(i) = 9;
        virtual ~Layout4() = default;
    };
    struct Layout5 : Layout4, Trivial
    {
        prop_get(j) { return j_; }
        prop_get(k) { return k_; }
        char j_ = 10;
        std::string k_ = "11";
    };

    void take_string_view(std::string_view text, std::string& target) { target = text; }

    // the only setter takes another type
    struct Label
    {
        int calls = 0;
        std::string prop_auto(text) = "init";
        prop_set(text, const char* new_text)
        {
            ++calls;
            field = new_text;
        }
    };

    // an owning container that is trivially copyable
    class FixedList
    {
        int data_[3] = {10, 20, 30};

    public:
        const int* begin() const { return data_; }
        const int* end() const { return data_ + 3; }
        const int& operator[](int i) const { return data_[i]; }
    };
    class Returned
    {
        int array_[3] = {1, 2, 3};
        std::string name_;
        std::vector<int> list_;

    public:
        prop_get(shared)->std::shared_ptr<int> { return std::make_shared<int>(42); }
        prop_get(fixed)->FixedList { return {}; }
        prop_get(unique_list)->std::vector<std::unique_ptr<int>>
        {
            std::vector<std::unique_ptr<int>> result;
            result.push_back(std::make_unique<int>(3));
            return result;
        }
        using Array = int[3];
        prop_get(array)->const Array& { return array_; }
        prop_get(literal)->const char* { return "abc"; }
        prop_get(name)->const std::string& { return name_; }
        prop_set(name) { name_ = std::move(value); }
        prop_get(list)->const std::vector<int>& { return list_; }
        void reset() { list = {1, 2}; }

    private:
        prop_set(list) { list_ = std::move(value); }
    };

#if defined(__cpp_lib_expected)
    struct Expected
    {
        std::expected<int, std::string> value_ = 42;
        std::expected<int, std::string> prop_auto(value) = 42;
        prop_get(reference)->const auto& { return value_; }
        prop_get(copy) { return value_; }
        std::expected<int, std::string> prop_auto(limited, get) = std::unexpected("error");
    };
#endif

    struct VirtualBase
    {
        int pad = 1;
    };
    struct Shape
    {
        virtual ~Shape() = default;
        prop_virtual_get(area)->double = 0;
        prop_virtual_get(id)->int { return 0; }
        prop_virtual_set(id) = 0;
    };
    struct Square : virtual VirtualBase, Shape
    {
        double side = 3;
        int id_ = 1;
        mutable std::mutex mutex_;

        prop_override_get(area)
        {
            static const double unit = 1;
            std::lock_guard<std::mutex> lock(mutex_);
            return side * side * unit;
        }
        prop_override_get(id) { return id_; }
        prop_override_set(id) { id_ = value; }
        prop_get(padding)->int { return pad; }
        prop_set(padding) { pad = value; }
    };

    struct Point
    {
        int x_ = 1;
        int y_ = 2;
        prop_get(x)->int { return x_; }
        prop_get(y)->int { return y_; }
        std::string prop_auto(name) = "p";
        auto operator<=>(const Point&) const = default;
    };
}  // namespace

TEST(Property, GetAndSet)
{
    Values v;
    v.num = 2;
    static_assert(std::same_as<const double&, decltype(v.num())>);
    static_assert(std::same_as<double, decltype(v.squared())>);
    EXPECT_EQ(2, v.num());
    EXPECT_EQ(4, v.squared());
    EXPECT_EQ(4, v.doubled());
    EXPECT_EQ(5, Values(5).num());
    EXPECT_THROW(v.num = -1, std::invalid_argument);
    EXPECT_THROW(v.num -= 10, std::invalid_argument);
    EXPECT_EQ(2, v.num());

    const double& reference = v.num;
    EXPECT_EQ(2, reference);
    constexpr auto func = [](double d) { return d; };
    EXPECT_EQ(2, func(v.num));
    std::string text = v.text;
    EXPECT_EQ("text", text);

    v.text = "abc";
    v.list = {4, 5};
    EXPECT_EQ("abc", v.text());
    EXPECT_EQ(2u, v.list->size());

    v.bits = 3;
    switch (v.bits())
    {
        case 3:
            break;
        default:
            FAIL();
    }
}

TEST(Property, HasNoSize)
{
    struct Fields
    {
        int x_, y_;
        std::string name;
    };
#if !defined(_MSC_VER)  // empty members take one byte
    static_assert(sizeof(Point) == sizeof(Fields));
#endif
    static_assert(std::is_empty_v<decltype(Point::x)>);
    static_assert(sizeof(Trivial::a) == sizeof(int));
}

TEST(Property, Constraints)
{
    using num = decltype(Values::num);
    using squared = decltype(Values::squared);

    static_assert(std::is_assignable_v<num&, double>);
    static_assert(std::is_assignable_v<num&, int>);
    static_assert(std::is_assignable_v<num&, squared&>);
    static_assert(std::is_assignable_v<num&, const decltype(Values::bits)&>);
    static_assert(std::is_assignable_v<num&, num&>);
    static_assert(std::is_assignable_v<num&, const num&>);
    static_assert(!std::is_assignable_v<num&, std::string>);
    static_assert(modifiable<num>);

    static_assert(std::is_convertible_v<const squared&, double>);
    static_assert(!std::is_assignable_v<squared&, double>);
    static_assert(!std::is_assignable_v<squared&, num&>);
    static_assert(!std::is_assignable_v<squared&, squared&>);
    static_assert(!std::is_assignable_v<squared&, const squared&>);
    static_assert(!modifiable<squared>);

    // no write through a const object
    static_assert(!std::is_assignable_v<const num&, double>);
    static_assert(!modifiable<const num>);
    static_assert(!std::is_assignable_v<const decltype(Automatic::number)&, int>);
    static_assert(!modifiable<const decltype(Automatic::number)>);

    // private setters
    static_assert(!std::is_assignable_v<decltype(Counter::x)&, double>);
    static_assert(!std::is_assignable_v<decltype(Counter::count)&, int>);
    static_assert(!std::is_assignable_v<decltype(Counter::x)&, decltype(Counter::x)&>);
    static_assert(!std::is_assignable_v<decltype(Counter::x)&, const decltype(Counter::x)&>);
    static_assert(!std::is_assignable_v<decltype(Counter::count)&, const decltype(Counter::count)&>);
    static_assert(!modifiable<decltype(Counter::x)>);
    static_assert(!modifiable<decltype(Counter::count)>);

    // a property cannot leave its object
    static_assert(!std::is_copy_constructible_v<num>);
    static_assert(!std::is_move_constructible_v<num>);
    static_assert(!std::is_copy_constructible_v<decltype(Automatic::number)>);
}

TEST(Property, PrivateSetter)
{
    Counter c;
    c.hit();
    EXPECT_EQ(3, c.count());
    EXPECT_EQ(5, c.x());
}

TEST(Property, OverloadedSetters)
{
    Overloaded a, b;
    a.name = 42;
    b.name = a.name;
    EXPECT_EQ("42", b.name());
    b.name = "text";
    a = b;
    EXPECT_EQ("text", a.name());
}

TEST(Property, AssignmentResult)
{
    Values v;
    static_assert(std::same_as<decltype(v.num)&, decltype(v.num = 1.0)>);
    static_assert(std::same_as<decltype(v.num)&, decltype(v.num += 1.0)>);
    static_assert(std::same_as<decltype(v.num)&, decltype(++v.num)>);

    int stored = v.clamped = 99;
    EXPECT_EQ(10, stored);
    stored = v.clamped += 5;
    EXPECT_EQ(10, stored);
    v.num = v.clamped = 50;
    EXPECT_EQ(10, v.num());
}

TEST(Property, Operators)
{
    Values v;
    v.num = 4;
    EXPECT_EQ(4, v.num++);
    EXPECT_EQ(5, v.num--);
    EXPECT_EQ(5, (++v.num)());
    EXPECT_EQ(4, (--v.num)());
    v.num += 2;
    v.num *= 3;
    v.num /= 2;
    v.num -= 1;
    EXPECT_EQ(8, v.num());
    EXPECT_EQ(10, v.num + 2);
    EXPECT_EQ(10, 2 + v.num);
    EXPECT_EQ(-8, -v.num);
    EXPECT_EQ(16, v.num + v.num);
    EXPECT_TRUE(v.num > 7 && 9 > v.num);

    v.num_reads = 0;
    v.num += 1;
    EXPECT_EQ(1, v.num_reads);

    v.bits = 0b1000;
    v.bits <<= 1;
    v.bits >>= 2;
    v.bits |= 0b1;
    v.bits ^= 0b100;
    v.bits &= 0b11;
    v.bits %= 2;
    v.bits += v.bits;
    EXPECT_EQ(2, v.bits());
    EXPECT_EQ(~2, ~v.bits);
    EXPECT_EQ(4, v.bits << 1);

    std::ostringstream os;
    os << v.text << v.bits;
    EXPECT_EQ("text2", os.str());
    v.text += "!";
    EXPECT_TRUE(v.text == "text!");
    EXPECT_EQ('e', v.text[1]);
}

TEST(Property, Comparison)
{
    Values v;
    const std::string b = "b";
    v.text = "a";
    EXPECT_TRUE(v.text < b && b > v.text && v.text != b && v.text <= v.text);
    EXPECT_TRUE((v.text <=> b) < 0);
    EXPECT_TRUE((v.num <=> v.num) == 0);
    EXPECT_TRUE(v.num == v.num && v.num != v.bits);

    // the constness of the other operand must not change the result
    const std::optional<int> empty;
    std::optional<int> mutable_empty;
    EXPECT_TRUE(v.opt_int == empty && empty == v.opt_int && mutable_empty == v.opt_int);
    EXPECT_FALSE(v.opt_int != empty || empty < v.opt_int || v.opt_int > empty);
    EXPECT_TRUE(v.opt_int <= empty && empty >= v.opt_int && (empty <=> v.opt_int) == 0);
    v.opt_int = 3;
    EXPECT_TRUE(v.opt_int == 3 && 3 == v.opt_int && v.opt_int > 2 && v.opt_int != empty);
    Automatic a;
    EXPECT_TRUE(a.opt == empty && empty == a.opt && a.opt != v.opt_int);

    Point p, q;
    EXPECT_TRUE(p == q && (p <=> q) == 0);
    q.y_ = 3;
    EXPECT_TRUE(p < q);
}

TEST(Property, ConditionsShortCircuit)
{
    Values v;
    v.num_reads = 0;
    EXPECT_FALSE(v.flag && v.num > 0);
    EXPECT_TRUE(!v.flag || v.num > 0);
    EXPECT_EQ(0, v.num_reads);

    EXPECT_FALSE(v.ptr);
    EXPECT_FALSE(v.ptr && v.ptr->num > 0);
    v.ptr = std::make_shared<Item>();
    EXPECT_TRUE(v.ptr && v.ptr->num > 0);
    EXPECT_TRUE(v.opt ? true : false);

    // std::optional<bool> keeps its own value instead of has_value()
    std::optional<bool> copy(v.opt_flag);
    EXPECT_TRUE(copy.has_value());
    EXPECT_FALSE(*copy);
}

TEST(Property, MemberAccess)
{
    Values v;
    EXPECT_EQ(4u, v.text->size());
    EXPECT_EQ(3u, v.list_copy->size());
    EXPECT_EQ(2, v.opt->num);
    v.ptr = std::make_shared<Item>();
    EXPECT_EQ(2, v.ptr->num);
    EXPECT_EQ(2, v.raw->num);
    EXPECT_TRUE(v.opt.has_value());
    v.opt = std::nullopt;
    EXPECT_FALSE(v.opt.has_value());
}

TEST(Property, ElementAccess)
{
    Values v;
    int sum = 0;
    for (int i : v.list) sum += i;
    for (int i : v.list_view) sum += i;
    EXPECT_EQ(12, sum);
    static_assert(iterable<decltype(Values::list)> && iterable<decltype(Values::list_copy)>);
    static_assert(std::ranges::range<decltype(Values::list)> && !std::ranges::range<decltype(Values::list_copy)>);

    // a returned owner dies at the end of the access, so its element is copied
    static_assert(std::same_as<int, decltype(v.list_copy[0])>);
    static_assert(std::same_as<bool, decltype(v.flags_copy[0])>);
    static_assert(std::same_as<int, decltype(*v.new_unique)>);
    static_assert(std::same_as<const int&, decltype(v.list_view[0])>);
    static_assert(std::same_as<const int&, decltype(v.list[0])>);
    EXPECT_EQ(2, v.list_copy[1]);
    EXPECT_TRUE(v.flags_copy[0]);
    EXPECT_EQ(3, *v.new_unique);
    EXPECT_EQ(10, v.map->at(1));
    EXPECT_EQ(3, v.list_view[2]);
}

TEST(Property, MoveIntoSetter)
{
    Values v;
    v.unique = std::make_unique<int>(5);
    EXPECT_EQ(5, *v.unique);
    std::string text(100, 'a');
    const auto* data = text.data();
    v.text = std::move(text);
    EXPECT_EQ(data, v.text().data());
}

TEST(Property, VirtualAccessors)
{
    Square s;
    Shape& shape = s;
    shape.id = 7;
    EXPECT_EQ(9, shape.area());
    EXPECT_EQ(7, shape.id());
    EXPECT_EQ(7, s.id());
    s.id = 8;
    EXPECT_EQ(8, shape.id());
    s.padding = 5;
    EXPECT_EQ(5, s.padding());
    EXPECT_EQ(5, s.pad);
}

TEST(Property, OverrideOnlyTheGetter)
{
    GetOnlyOverridden g;
    g.id = 5;
    EXPECT_EQ(6, g.id());
    EXPECT_EQ(6, static_cast<GetOnlyOverride&>(g).id());
}

TEST(Property, CopyDoesNotCallSetters)
{
    Counted a, b;
    b.limit = 100;
    b.x = 50;
    b.level = 60;
    a.calls = b.calls = 0;

    b.unique = std::make_unique<int>(1);
    a = std::move(b);
    EXPECT_EQ(0, a.calls);
    EXPECT_EQ(50, a.x());
    EXPECT_EQ(60, a.level());
    EXPECT_EQ(1, *a.unique);

    Generic<int> d, e;
    d.content = 3;
    e = d;
    EXPECT_EQ(3, e.content());

    Label l, m;
    l.text = "abc";
    m = l;
    EXPECT_EQ("abc", m.text());
    EXPECT_EQ(1, m.calls);
}

TEST(Property, AssignmentOfPropertyCallsSetter)
{
    Counted a, b;
    a.limit = 100;
    a.x = 50;
    a.level = 60;
    const Counted& constant = a;
    b.x = a.x;
    b.x = constant.x;
    b.x = std::move(a).x;
    b.level = a.level;
    b.level = constant.level;
    b.level = std::move(a).level;
    EXPECT_EQ(6, b.calls);
    EXPECT_EQ(10, b.x());
    EXPECT_EQ(10, b.level());
    b.take(a);
    EXPECT_EQ(8, b.calls);
    b.x = b.x;
    EXPECT_EQ(9, b.calls);

    UserAssignment c, d;
    c = d;
    EXPECT_EQ(1, c.calls);
}

TEST(Property, MixedCopiesAndAssignments)
{
    int& calls = CopyableCounted::calls;
    CopyableCounted a, b;
    a.x = 5;
    a.text = "b";
    calls = 0;
    for (int i = 0; i < 3; ++i)
    {
        b = a;
        EXPECT_EQ(3 * i, calls);
        EXPECT_TRUE(a == b);
        b.x = a.x;
        b.text = a.text;
        b.x = a.x;
        EXPECT_EQ(3 * i + 3, calls);
    }

    Nested n, o;
    n.x = 7;
    n.member.x = 8;
    n.array[1].text = "c";
    calls = 0;
    o = n;
    EXPECT_EQ(7, o.x());
    EXPECT_EQ(8, o.member.x());
    EXPECT_EQ("c", o.array[1].text());
    EXPECT_EQ(0, calls);
    o.inner = n.inner;
    EXPECT_EQ(1, calls);
    o.inner = n.array[1];
    EXPECT_EQ(2, calls);
    EXPECT_EQ("c", o.member.text());
    o.array[0].x = n.array[0].x;
    EXPECT_EQ(3, calls);

    std::vector<CopyableCounted> list(20), other(20);
    for (int i = 0; i < 20; ++i) list[i].x = 20 - i;
    calls = 0;
    other = list;
    std::copy(list.begin(), list.end(), other.begin());
    std::sort(list.begin(), list.end(), [](const auto& l, const auto& r) { return l.x < r.x; });
    std::swap(list[0], list[1]);
    EXPECT_EQ(0, calls);
    EXPECT_EQ(2, list[0].x());
    list[0].x = list[1].x;
    EXPECT_EQ(1, calls);
}

TEST(Property, AssignmentInDefaultMemberInitializer)
{
    InitializedByAssignment a;
    a.x_ = 5;
    InitializedByAssignment::source = &a;
    const InitializedByAssignment b;
    InitializedByAssignment::source = nullptr;
    EXPECT_EQ(1, InitializedByAssignment::calls);
    EXPECT_EQ(5, b.copied);
}

// the assignments must not need the mark where the compiler supports it
TEST(Property, CallerIsKnown)
{
#if defined(__GNUC__) && __GNUC__ >= 14 && !defined(__clang__)
    static_assert(cpp_property::detail::caller_is_known);
#endif
    CopyableCounted a, b;
    cpp_property::detail::announce_owner_assignment(__builtin_addressof(a.x));
    CopyableCounted::calls = 0;
    a.x = std::as_const(b).x;
    EXPECT_EQ(cpp_property::detail::caller_is_known ? 1 : 0, CopyableCounted::calls);
    // the assignment of the owner takes a const object
    a.x = b.x;
    EXPECT_EQ(cpp_property::detail::caller_is_known ? 2 : 1, CopyableCounted::calls);
    cpp_property::detail::assigned_with_owner = cpp_property::detail::assigned_property::none;
}

TEST(Property, WrittenAndDefaultedAssignments)
{
    MixedAssignments a, b;
    b.x_ = 5;
    a = b;
    EXPECT_EQ(1, a.calls);
    a = std::move(b);
    EXPECT_EQ(0, a.calls);
    EXPECT_EQ(5, a.x());

    DefaultedLater<std::string> c, d;
    d.x = "abc";
    d.calls = 0;
    c = d;
    EXPECT_EQ(0, c.calls);
    EXPECT_EQ("abc", c.x());
    c.x = d.x;
    EXPECT_EQ(1, c.calls);

    // the assignment of another class
    Assigner e, f;
    f.owner.x_ = 7;
    e = f;
    EXPECT_EQ(1, e.owner.calls);
    EXPECT_EQ(7, e.owner.x());
}

TEST(Property, AssignmentOfUnusualTypes)
{
    static_assert(!std::is_copy_assignable_v<NotAssignable> && !std::is_move_assignable_v<NotAssignable>);
    NotAssignable a, b;
    a.constant = b.constant;
    EXPECT_EQ(1, a.calls);

    static_assert(!std::is_copy_assignable_v<MoveOnly> && std::is_nothrow_move_assignable_v<MoveOnly>);
    MoveOnly c, d;
    d.unique = std::make_unique<int>(3);
    c = std::move(d);
    EXPECT_EQ(3, *c.unique);
    c.calls = 0;
    c = MoveOnly();
    EXPECT_EQ(0, c.calls);

    ConstResult e, f;
    f.x_ = 9;
    e = f;
    EXPECT_EQ(0, e.calls);
    e.x = f.x;
    EXPECT_EQ(1, e.calls);
    EXPECT_EQ(9, e.x());

    SelfReference g, h, i;
    g.next = h.next = &i;
    h.number = i.number = 5;
    g.target = h.target;
    EXPECT_EQ(1, g.calls);

    int source = 1, target = 2;
    const View view{&source};
    View{& target}.number = view.number;
    EXPECT_EQ(1, target);

    GenericDerived<int> j;
    GenericBase<int>& base = j;
    base.id = 7;
    EXPECT_EQ(7, j.id());

    UnusualElements k;
    static_cast<void>(k);
}

TEST(AutoProperty, ChainedAssignment)
{
    Trivial a, b, c{.a = 42};
    a.a = b.a = c.a;
    EXPECT_EQ(42, a.a());
    int value = (b.a = c.a);
    EXPECT_EQ(42, value);
    (b.a = c.a) += 1;
    EXPECT_EQ(43, b.a());
    EXPECT_TRUE((b.a = c.a) == 42 && (b.a = c.a) == c.a);
    Automatic d, e;
    EXPECT_EQ(4u, (d.text = e.text)->size());
    const std::optional<int> empty;
    EXPECT_TRUE((d.opt = e.opt) == empty && empty == (d.opt = e.opt));
#if defined(__cpp_lib_expected)
    Expected f, g;
    const std::expected<int, std::string> error = std::unexpected("error");
    g.value = error;
    EXPECT_TRUE((f.value = g.value) == error && error == (f.value = g.value));
#endif
}

TEST(AutoProperty, LimitedAccessors)
{
    static_assert(!limited_is_writable<Limited>);
    static_assert(std::is_trivially_copyable_v<LimitedAggregate> && sizeof(LimitedAggregate) == 2 * sizeof(int));
    Limited a(3), b;
    a.hit();
    b = a;
    EXPECT_EQ(3, b.id());
    EXPECT_EQ(4, b.hits());
    EXPECT_EQ((std::vector<int>{4, 5, 6}), b.items());
    EXPECT_EQ(6, b.items[2]);
    EXPECT_EQ(7, Limited().id());

    LimitedAggregate c{.x = 5}, d;
    d = c;
    EXPECT_EQ(5, d.x());
    EXPECT_EQ(2, d.y());
}

TEST(Property, DeducedType)
{
    Deduced d;
    static_assert(std::same_as<double, decltype(d.area())>);
    static_assert(std::same_as<std::string, decltype(d.name())>);
    static_assert(std::same_as<const std::vector<int>&, decltype(d.items())>);
    static_assert(std::same_as<const int&, decltype(d.first())>);
    static_assert(std::same_as<char, decltype(d.kind())>);
    static_assert(!std::is_assignable_v<decltype(d.area)&, double>);

    long double wide = d.area;
    EXPECT_EQ(6, wide);
    std::string text = d.name;
    text = d.name;
    EXPECT_EQ("abc", text);
    EXPECT_TRUE(d.count ? true : false);
    EXPECT_TRUE(!d.is_wide && d.pointer && *d.pointer == 4);
    const int array[] = {0, 1, 2, 3};
    EXPECT_EQ(3, array[d.count]);
    EXPECT_EQ(12, d.twice());
    EXPECT_EQ(8, d.sum());
    EXPECT_EQ(3u, d.name->size());
    EXPECT_TRUE(d.name == "abc" && d.area + 1 == 7.0);
    int sum = 0;
    for (int i : d.items) sum += i;
    for (int i : d.even()) sum += i;
    EXPECT_EQ(8, sum);
    switch (d.count())
    {
        case 3:
            break;
        default:
            FAIL();
    }

    GenericDeduced<std::string> a, b;
    a.content = "x";
    b = a;
    EXPECT_EQ("x", b.copy());
    EXPECT_EQ("x", b.content());
}

TEST(Property, DefinitionOutsideOfClass)
{
    Declared d;
    d.x = 2.5;
    d.level = 50;
    d.text = "abc";
    EXPECT_EQ(2.5, d.x());
    EXPECT_EQ(10, d.level());
    EXPECT_EQ("abc", d.text());
    EXPECT_EQ(9, d.id());
}

TEST(Property, CallOfBaseAccessors)
{
    SnappingSlider s;
    Slider& base = s;
    base.position = 47;
    EXPECT_EQ(41, base.position());
    EXPECT_EQ(41, s.position());

    ImplicitSlider i;
    EXPECT_EQ(5, i.position());
    EXPECT_EQ(5, static_cast<Slider&>(i).position());

    HidingSlider h;
    h.position = 8;
    EXPECT_EQ(8, h.position());
    EXPECT_EQ(1, static_cast<Slider&>(h).position());
}

TEST(Property, StandardConversions)
{
    Values v;
    const double& reference = v.num;
    v.num = 8;
    EXPECT_EQ(8, reference);

    Convertible c;
    const Item& base = c.item;
    EXPECT_EQ(static_cast<const Item*>(&c.item_), &base);
    SpecialItem copy = c.item;
    EXPECT_EQ(3, copy.extra);
    std::vector<int> list = v.list;
    EXPECT_EQ(3u, list.size());
    Item* base_pointer = c.pointer;
    const SpecialItem* constant_pointer = c.pointer;
    const void* void_pointer = c.pointer;
    EXPECT_TRUE(c.pointer && base_pointer == constant_pointer && void_pointer == constant_pointer);
    const int* first = c.array;
    EXPECT_EQ(2, first[1]);
    int direction = c.direction;
    EXPECT_EQ(2, direction);
    EXPECT_TRUE(c.direction ? true : false);
    std::wstring_view wide = c.wide;
    EXPECT_EQ(L"wide", wide);
    int status = c.status;
    EXPECT_EQ(5, status);
}

TEST(Property, OverloadResolutionLikeValue)
{
    Overloads o;
    EXPECT_EQ(1, overload(o.pointer));
    EXPECT_EQ(2, overload(o.constant));
    EXPECT_EQ(3, overload(o.text));
    EXPECT_EQ(4, overload(o.object));
    EXPECT_EQ(5, overload(o.item));
    EXPECT_EQ(5, overload(o.item_value));
    EXPECT_EQ(7, overload(o.direction));
    EXPECT_EQ(9, overload(o.handle));
    EXPECT_EQ("2", std::to_string(o.direction));

    int* const& pointer = o.pointer;
    EXPECT_EQ(&o.pointer_, &pointer);
    const Item& base = o.item_value;
    EXPECT_EQ(2, base.num);
    bool valid = o.pointer;
    EXPECT_TRUE(valid);
    static_assert(!std::is_convertible_v<decltype((o.handle)), int*>);
}

TEST(Property, ElementOfSharedObject)
{
    const Convertible c;
    std::string copy = *c.shared;
    EXPECT_EQ(std::string(40, 'a'), copy);
    EXPECT_EQ(copy, *c.shared_);
}

TEST(Property, DefaultedComparisonWithDeducedType)
{
    ComparableDeduced a, b;
    EXPECT_TRUE(a == b);
    b.x_ = 2;
    EXPECT_TRUE(a != b);
}

TEST(Property, OverrideOfProtectedAccessors)
{
    ProtectedDerived d;
    d.write(5);
    EXPECT_EQ(20, d.read());
}

TEST(Property, StreamDoesNotBypassSetter)
{
    int number = 0;
    MutableReference m{.target = &number};
    std::istringstream stream("3");
    stream >> m.number;
    EXPECT_EQ(1, m.calls);
    EXPECT_EQ(30, number);
}

TEST(Property, StreamNeedsSetter)
{
    static_assert(extractable<decltype(WriteThroughReference::open)>);
    static_assert(!extractable<const decltype(WriteThroughReference::open)>);
    static_assert(!extractable<decltype(WriteThroughReference::read_only)>);
    static_assert(!extractable<decltype(WriteThroughReference::guarded)>);
    static_assert(!std::is_convertible_v<decltype((WriteThroughReference::read_only)), int&>);
}

TEST(AutoProperty, LimitedValues)
{
    LimitedValues v;
    const std::optional<int> empty;
    EXPECT_TRUE(v.opt == empty && empty == v.opt && !(empty != v.opt) && !(empty < v.opt));
    v.append();
    EXPECT_EQ("ab", v.text());
}

TEST(Property, LayoutOfDerivedClasses)
{
    Layout5 o;
    const auto address = [&o](const auto& member) {
        return reinterpret_cast<const char*>(std::addressof(member)) - reinterpret_cast<const char*>(std::addressof(o));
    };
    // the members with a value, in the order of their declaration
    const std::vector<std::ptrdiff_t> order = {
        address(o.a_),         address(o.Layout1::b), address(o.c), address(o.d), address(o.e_),
        address(o.f_),         address(o.g),          address(o.h), address(o.i), address(o.Trivial::a),
        address(o.Trivial::b), address(o.j_),         address(o.k_)};
    EXPECT_TRUE(std::is_sorted(order.begin(), order.end()));
    EXPECT_EQ(order.end(), std::adjacent_find(order.begin(), order.end()));

    o.d = 40;
    o.e = 50;
    o.i = 90;
    Layout5 copy;
    copy = o;
    EXPECT_EQ(1, copy.Layout1::a());
    EXPECT_EQ(2, copy.Layout1::b());
    EXPECT_EQ(3, copy.c());
    EXPECT_EQ(40, copy.d());
    EXPECT_EQ(50, copy.e());
    EXPECT_EQ(6, copy.f());
    EXPECT_EQ(7, copy.g());
    EXPECT_EQ(8, copy.h());
    EXPECT_EQ(90, copy.i());
    EXPECT_EQ(1, copy.Trivial::a());
    EXPECT_EQ(10, copy.j());
    EXPECT_EQ("11", copy.k());
}

TEST(Property, ConversionToStringView)
{
    Values v;
    Automatic a;
    std::string target;
    take_string_view(v.text, target);
    EXPECT_EQ("text", target);
    take_string_view(a.text, target);
    EXPECT_EQ("none", target);
    // the string of a returned object would be destroyed
    static_assert(!std::is_convertible_v<decltype(Deduced::name)&, std::string_view>);
}

TEST(Property, ReadFromStream)
{
    Values v;
    std::istringstream stream("3.5 50 word x");
    stream >> v.num >> v.clamped >> v.text;
    EXPECT_EQ(3.5, v.num());
    EXPECT_EQ(10, v.clamped());
    EXPECT_EQ("word", v.text());
    stream >> v.clamped;
    EXPECT_TRUE(stream.fail());
    EXPECT_EQ(10, v.clamped());

    // it is still a shift for numbers
    int number = 32;
    EXPECT_EQ(4, number >> (v.bits - 5));
}

TEST(Property, PublicNames)
{
    static_assert(cpp_property::property_type<decltype(Values::num)>);
    static_assert(cpp_property::property_type<decltype(Automatic::number)&>);
    static_assert(!cpp_property::property_type<int>);
    static_assert(std::same_as<double, cpp_property::value_t<decltype(Values::num)>>);
    static_assert(CPP_PROPERTY_VERSION == 20000);
}

TEST(Property, ComparisonOfArrays)
{
    WithArray a, b;
    EXPECT_TRUE(a == b && a.array == b.array);
    b.array_[1][1] = 0;
    EXPECT_TRUE(a != b && a.array != b.array);
    static_assert(!std::equality_comparable<decltype(IncomparableArray::array)>);
}

TEST(Property, TriviallyCopyableWithoutSetter)
{
    static_assert(std::is_trivially_copyable_v<ReadOnly>);
    static_assert(std::is_trivially_copyable_v<Trivial>);
    static_assert(!std::is_trivially_copyable_v<UserAssignment>);
    static_assert(!std::is_trivially_copy_assignable_v<Generic<int>>);
    static_assert(std::is_trivially_copy_constructible_v<Generic<int>>);
    static_assert(!std::is_copy_assignable_v<Counted> && std::is_move_assignable_v<Counted>);
#if !defined(_MSC_VER)
    static_assert(sizeof(ReadOnly) == sizeof(int) && sizeof(Trivial) == 2 * sizeof(double));
#endif

    constexpr int assigned = [] {
        Trivial a, b;
        a.a = 7;
        b = a;
        return b.a();
    }();
    static_assert(assigned == 7);
}

TEST(Property, ElementOfReturnedOwner)
{
    Returned r;
    static_assert(std::same_as<int, decltype(*r.shared)>);
    static_assert(std::same_as<int, decltype(r.fixed[0])>);
    static_assert(iterable<decltype(Returned::fixed)>);
    EXPECT_EQ(42, *r.shared);
    EXPECT_EQ(20, r.fixed[1]);
    std::unique_ptr<int> element;
    element = r.unique_list[0];
    EXPECT_EQ(3, *element);
    int sum = 0;
    for (int i : r.array) sum += i;
    EXPECT_EQ(6, sum);

    r.name = r.literal;
    EXPECT_EQ("abc", r.name());
    r.reset();
    EXPECT_EQ(2u, r.list->size());
}

TEST(Property, CopyOfOwner)
{
    Counter a;
    a.hit();
    Counter b = a;
    b.hit();
    EXPECT_EQ(3, a.count());
    EXPECT_EQ(6, b.count());
    a = b;
    EXPECT_EQ(6, a.count());
    EXPECT_EQ(5, a.x());

    Generic<std::string> g;
    g.content = "abc";
    g.automatic = "auto";
    Generic<std::string> h = g;
    h.content += "def";
    EXPECT_EQ("abc", g.content());
    EXPECT_EQ("abcdef", h.read_only());
    g = h;
    EXPECT_EQ("abcdef", g.content());
    EXPECT_EQ("auto", g.automatic());

    std::vector<Generic<int>> list(3);
    for (int i = 0; i < 3; ++i) list[i].content = 3 - i;
    list.insert(list.begin(), list[2]);
    list[0].content = 9;
    std::sort(list.begin(), list.end(), [](const auto& l, const auto& r) { return l.content < r.content; });
    EXPECT_EQ(1, list[0].content());
    EXPECT_EQ(9, list[3].content());

    auto returned = [](bool first) {
        Counter c, d;
        c.hit();
        if (first) return c;
        return d;
    };
    EXPECT_EQ(3, returned(true).count());
    EXPECT_EQ(0, returned(false).count());
}

TEST(AutoProperty, ValueAndInitialValue)
{
    Automatic a;
    EXPECT_EQ(5, a.number());
    EXPECT_EQ("none", a.text());
    EXPECT_EQ(4, a.map->at(3));
    EXPECT_EQ(2u, a.words->size());
    a.number = 7;
    a.number += 1;
    ++a.number;
    EXPECT_EQ(9, a.number--);
    EXPECT_EQ(8, a.number());
    int target = 1;
    a.pointer = &target;
    *a.pointer = 2;
    EXPECT_EQ(2, target);
    EXPECT_EQ('b', a.literal[1]);
    a.unique = std::make_unique<int>(1);
    EXPECT_EQ(1, *a.unique);

    Trivial t{.a = 3, .b = 4};
    EXPECT_EQ(3, t.a());
    constexpr Trivial constant{};
    static_assert(constant.a() == 1 && constant.b == 2.0);
    static_assert(std::is_trivially_copyable_v<Trivial>);
    static_assert(std::is_aggregate_v<Trivial>);
}

TEST(AutoProperty, ModifyInPlace)
{
    Automatic a;
    switch (a.number)
    {
        case 5:
            break;
        default:
            FAIL();
    }

    std::string text;
    text.reserve(200);
    a.text = std::move(text);
    const auto* data = a.text->data();
    a.text += std::string(100, 'b');
    EXPECT_EQ(data, a.text->data());
}

TEST(AutoProperty, ContentIsAsConstantAsResultOfGetter)
{
    static_assert(!content_is_writable<decltype(Automatic::list)>);
    static_assert(!content_is_writable<decltype(Values::list)>);
    static_assert(!content_is_writable<decltype(Values::list_copy)>);
    static_assert(!assignable_in_place<decltype(Automatic::number)>);
    static_assert(!assignable_in_place<decltype(Automatic::opt)>);
    static_assert(std::same_as<const int&, decltype(std::declval<Automatic&>().list[0])>);
    static_assert(std::same_as<const int&, decltype(*std::declval<Automatic&>().opt)>);

    Automatic a;
    a.list = {1, 2};
    int sum = a.list[1] + static_cast<int>(a.list->size());
    for (const int& i : a.list) sum += i;
    EXPECT_EQ(7, sum);

    static_assert(content_is_writable<decltype(MutableContent::list)>);
    MutableContent m;
    m.list->push_back(3);
    m.list[0] = 10;
    for (int& i : m.list) ++i;
    EXPECT_EQ((std::vector<int>{11, 4}), m.list());
}

TEST(AutoProperty, GetterReturnsReference)
{
    using List = decltype(ByReference::list);
    static_assert(std::same_as<std::vector<int>&, decltype(std::declval<ByReference&>().list())>);
    static_assert(std::same_as<const std::vector<int>&, decltype(std::declval<const ByReference&>().list())>);
    static_assert(content_is_writable<List> && !content_is_writable<const List>);
    static_assert(!std::is_assignable_v<List&, std::vector<int>> && !std::is_assignable_v<List&, List&>);
    static_assert(!std::is_convertible_v<List&, std::vector<int>&>);
    static_assert(!modifiable<decltype(ByReference::number)>);
    static_assert(std::is_trivially_copyable_v<TrivialByReference> && sizeof(TrivialByReference) == sizeof(int));

    ByReference r{.number = 3};
    r.list->push_back(4);
    r.list[0] = 10;
    for (int& i : r.list) ++i;
    r.list().push_back(5);
    EXPECT_EQ((std::vector<int>{11, 3, 5, 5}), r.list());
    r.map["key"] = 7;
    EXPECT_EQ(7, r.map->at("key"));
    *r.opt = 8;
    EXPECT_EQ(8, *r.opt);

    // reading works as for the other properties
    std::vector<int> copy = r.list;
    std::vector<int> direct(r.list);
    copy = r.list;
    EXPECT_TRUE(copy == r.list && r.list == direct && r.number == 3 && r.number + 1 == 4 && 2 < r.number);
    EXPECT_TRUE(r.opt == std::optional<int>(8) && r.text == "a" && "b" > r.text);
    const std::string& text = r.text;
    std::string_view view = r.text;
    EXPECT_EQ(text, view);
    std::istringstream stream("5 word");
    stream >> r.number() >> r.text();
    static_assert(!extractable<decltype(ByReference::number)>);
    EXPECT_EQ(5, r.number());
    EXPECT_EQ("word", r.text());

    ByReference other = r;
    other.list->clear();
    EXPECT_EQ(4u, r.list->size());
    r = other;
    EXPECT_TRUE(r.list->empty());
}

TEST(Property, DefaultedComparisonOfOwnerComparesFields)
{
    const ComputedMembers a{.x = 3}, b{.x = 3}, c{.x = 4};
    EXPECT_TRUE(a == b && a == a && !(a == c) && a != c);
    EXPECT_TRUE(a < c && c > a && a <= b && (a <=> b) == 0);
    EXPECT_EQ(0, ComputedMembers::calls);
    EXPECT_TRUE(std::set<ComputedMembers>({c, a}).begin()->x == 3);

    // a comparison that is written calls the getters
    EXPECT_TRUE(a.half == b.half && a.negative > c.negative && !(a.negative == c.negative));
    EXPECT_EQ(6, ComputedMembers::calls);
    EXPECT_FALSE(a.not_a_number == b.not_a_number);
    EXPECT_TRUE(a == b && a.half == b.half);
    EXPECT_TRUE(a.equals(b) && !a.equals(c));

    // the first use of a comparison in a constraint must not change it
    const ComparedInConstraint<int> f, g;
    static_assert(std::equality_comparable<ComparedInConstraint<int>>);
    EXPECT_TRUE(f == g);
    EXPECT_EQ(0, f.calls);
    EXPECT_TRUE(f.number == g.number);
    EXPECT_EQ(2, f.calls);

    const DerivedComputedMembers d, e;
    EXPECT_TRUE(d == e && d.half == e.half && d.twin == e.twin);
}

TEST(Property, ComparisonCallsLeftGetterFirst)
{
    const CallOrder first{.id = 1}, second{.id = 2};
    static_cast<void>(first.number == second.number);
    static_cast<void>(first.number < second.number);
    EXPECT_EQ((std::vector<int>{1, 2, 1, 2}), CallOrder::calls);
}

TEST(Property, ProjectionOfAlgorithms)
{
    std::vector<Projected> list(3);
    list[0].id = 5;
    list[1].id = 9;
    list[1].name_ = "b";
    EXPECT_EQ(1, std::ranges::find(list, 9, &Projected::id) - list.begin());
    EXPECT_EQ(1, std::ranges::find(list, std::string("b"), &Projected::name) - list.begin());
    EXPECT_EQ(1, std::ranges::count(list, 18, &Projected::twice));
    EXPECT_TRUE(std::ranges::equal(list, std::vector<int>{5, 9, 0}, {}, &Projected::id));
    EXPECT_EQ(9, std::ranges::max(list, {}, &Projected::id).id());
    std::ranges::sort(list, std::ranges::greater{}, &Projected::twice);
    EXPECT_EQ(1, std::ranges::lower_bound(list, 5, std::ranges::greater{}, &Projected::id) - list.begin());
    static_assert(std::equality_comparable_with<decltype((list[0].id)), long>);
    static_assert(std::totally_ordered_with<decltype((list[0].id)), decltype((list[0].twice))>);
    static_assert(!std::equality_comparable_with<decltype((list[0].id)), std::string>);
}

TEST(AutoProperty, ValueOfTemporaryObject)
{
    int sum = 0;
    for (const int i : Temporaries{}.list()) sum += i;
    EXPECT_EQ(6, sum);
    const std::string& extended = Temporaries{}.text();
    EXPECT_EQ(std::string(40, 'a'), extended);
    static_assert(std::same_as<std::string, decltype(Temporaries{}.text())>);
    static_assert(std::same_as<std::string, decltype(std::declval<const Temporaries>().text())>);
    static_assert(std::same_as<CopyOnly, decltype(Temporaries{}.copy_only())>);
    using Kept = decltype(Temporaries::kept);
    static_assert(std::is_invocable_v<Kept&> && !std::is_invocable_v<Kept> && !std::is_invocable_v<const Kept>);

    // only a value that everybody can write is moved out of the object
    Temporaries t;
    const int* const data = t.list->data();
    const std::vector<int> moved = std::move(t).list();
    EXPECT_EQ(data, moved.data());
    const std::string read_only = std::move(t.text)();
    const std::string checked = std::move(t.checked)();
    EXPECT_TRUE(t.text == read_only && t.checked == "checked" && checked == "checked");
    std::string assigned;
    assigned = std::move(t.text);
    auto pointer = std::move(t).pointer();
    EXPECT_EQ(7, *pointer);
}

TEST(Property, SettersTakeTheSameValues)
{
    using Plain = decltype(AcceptedValues::plain);
    using Checked = decltype(AcceptedValues::checked);
    using Computed = decltype(AcceptedValues::computed);
    const auto same = []<typename T>(std::type_identity<T>, bool expected) {
        return std::is_assignable_v<Plain&, T> == expected && std::is_assignable_v<Checked&, T> == expected &&
               std::is_assignable_v<Computed&, T> == expected;
    };
    EXPECT_TRUE(same(std::type_identity<std::string_view>{}, true));
    EXPECT_TRUE(same(std::type_identity<const char*>{}, true));
    EXPECT_TRUE(same(std::type_identity<std::string>{}, true));
    EXPECT_TRUE(same(std::type_identity<char>{}, false));
    EXPECT_TRUE(same(std::type_identity<int>{}, false));

    AcceptedValues a;
    const std::string_view view = "view";
    a.plain = view;
    a.checked = view;
    a.computed = view;
    EXPECT_TRUE(a.plain == "view" && a.checked == "view" && a.computed == "view");
    EXPECT_EQ(2, a.sets);
}

TEST(Property, OperandsWithoutAddress)
{
    WithoutAddress w;
    w.bits.low = 3;
    Automatic a;
    a.number = w.bits.low;
    EXPECT_TRUE(a.number == w.bits.low && a.number + w.bits.low == 6);
    AccessorCalls c;
    c.number = w.bits.low;
    c.number = WithoutAddress::constant;
    EXPECT_TRUE(c.number == WithoutAddress::constant && c.number * WithoutAddress::constant == 16);
}

TEST(Property, CallableValue)
{
    Callables c;
    const std::function<int(int)> function = c.function;
    EXPECT_EQ(4, function(2));
    EXPECT_EQ(4, c.computed()(2));
    const Greedy greedy = c.greedy;
    EXPECT_EQ(0, greedy.conversions);
    static_assert(!callable_directly<decltype(Callables::function)> &&
                  !callable_directly<decltype(Callables::pointer)> &&
                  !callable_directly<decltype(Callables::computed)>);
}

TEST(Property, NoexceptAccessors)
{
    static_assert(noexcept(std::declval<const NoexceptBase&>().cpp_property_get_x()));
    NoexceptDerived d;
    NoexceptBase& b = d;
    b.x = 4;
    EXPECT_EQ(8, b.x());
    static_assert(noexcept(d.cpp_property_get_x()) && noexcept(d.cpp_property_set_x(1, {})));
}

TEST(Property, ConstantInitialization)
{
    static constinit ConstantInitialized object{.x_ = 3};
    EXPECT_EQ(3, object.x);
}

TEST(Property, SubscriptOfReturnedMap)
{
    static_assert(!has_subscript<decltype(Values::map)> && has_subscript<decltype(Values::list_copy)>);
    static_assert(cpp_property::property_type<decltype(Values::num)>);
    static_assert(std::same_as<double, cpp_property::value_t<decltype(Values::num)>>);
}

TEST(Property, RangeForOfReturnedValue)
{
    const ReturnedRange r;
    int sum = 0;
    for (const int& i : r.list) sum += i;
    EXPECT_EQ(6, sum);
    EXPECT_EQ(1, r.calls);
    std::string text;
    for (auto& [key, value] : r.map) text += key + value;
    EXPECT_EQ("abcd", text);
    for (const bool b : r.flags) sum += b;
    EXPECT_EQ(7, sum);
    static_assert(std::same_as<const int&, decltype(*r.list.begin())>);
}

TEST(Property, RelatedSmartPointers)
{
    SmartPointers p;
    const std::shared_ptr<Item> base = p.field;
    const std::shared_ptr<const SpecialItem> constant = p.field;
    const std::weak_ptr<SpecialItem> weak = p.field;
    std::shared_ptr<Item> assigned;
    assigned = p.computed;
    const auto take = [](const std::shared_ptr<const Item>& item) { return item->num; };
    EXPECT_EQ(2, take(p.field) + take(p.computed) - base->num);
    EXPECT_TRUE(constant && !weak.expired() && assigned && p.field && p.computed);
    static_assert(!std::is_convertible_v<decltype((p.field)), std::shared_ptr<int>>);
    static_assert(std::is_convertible_v<decltype((p.view)), std::span<const int>>);
}

TEST(Property, MembersOfOptional)
{
    Optionals o;
    EXPECT_EQ(3, o.computed.value_or(3));
    EXPECT_EQ("none", o.text.value_or("none"));
    EXPECT_THROW(static_cast<void>(o.text.value()), std::bad_optional_access);
    o.text = "a";
    EXPECT_TRUE(o.text.has_value() && o.text.value() == "a" && o.text.value_or("none") == "a");
    static_assert(std::same_as<const std::string&, decltype(o.text.value())>);
    static_assert(std::same_as<int, decltype(o.computed.value())>);
}

TEST(AutoProperty, InitialValueInBraces)
{
    const Braces b;
    EXPECT_TRUE(b.color->red == 1 && b.color->blue == 3 && b.pair->second == "a" && b.list->size() == 2 &&
                b.fixed[1] == 5);
    EXPECT_EQ("bbb", b.text());
    const Braces designated{.color = {4, 5, 6}, .pair = {2, "b"}};
    EXPECT_TRUE(designated.color->red == 4 && designated.pair->second == "b");
}

TEST(Property, UseBeforeDeclaration)
{
    UseBeforeDeclaration u(-1);
    EXPECT_EQ(0, u.limit());
    u.add(2);
    EXPECT_EQ(2, u.limit());
}

TEST(Property, GetterOfTemplateReturnsItsClass)
{
    const Vector<double> v{.x = 2};
    EXPECT_EQ(-2, v.opposite->x());
    EXPECT_TRUE(v.opposite == Vector<double>{.x = -2});
}

TEST(Property, AssignmentOfOwnerAfterPropertyWithoutSetter)
{
    ReadOnlyFirst a, b;
    a = b;
    a = ReadOnlyFirst();
    EXPECT_EQ(0, a.sets);
    a.x = b.x;
    EXPECT_EQ(1, a.sets);
    PlainFirst c, d;
    d.level = 3;
    c = d;
    EXPECT_TRUE(c.sets == 0 && c.level == 3);
}

TEST(Property, CompoundAssignmentPassesResult)
{
    Compound c;
    c.velocity += std::valarray<double>{10, 20};
    EXPECT_TRUE(c.velocity()[0] == 11 && c.velocity()[1] == 22);
    c.number += 0.5;
    EXPECT_EQ(5.5, c.last);
    c.number += 0.5F;
    EXPECT_EQ(5.5, c.last);
    c.velocity += c.offset;
    EXPECT_TRUE(c.velocity()[0] == 21 && c.velocity()[1] == 42);
#if !defined(_MSC_VER)  // it copies the operand in the constraint of a lambda expression
    c.tokens += c.token;
    EXPECT_EQ(1, c.tokens->count);
#endif
    c.narrow += 1;
    EXPECT_EQ(32768, c.last);
    c.narrow += 0.5F;
    EXPECT_EQ(-32767.5, c.last);
    c.chosen += Term{};
    EXPECT_EQ(1, c.last);
    c.greedy += c.greedy;
    EXPECT_EQ(2, c.greedy->number);
    EXPECT_EQ(0, c.atomic++);
    EXPECT_EQ(2, ++c.atomic);
    EXPECT_EQ(0, c.next());
    EXPECT_EQ(1, c.previous());
    EXPECT_EQ(0, c.owned());
    c.optional.value() = 6;
    EXPECT_EQ(6, *c.optional);
}

TEST(Property, CastsOfEnumerations)
{
    Enumerations e;
    EXPECT_EQ(2, static_cast<int>(e.scoped));
    EXPECT_EQ(2.0, static_cast<double>(e.scoped));
    EXPECT_EQ(Scoped::second, static_cast<Scoped>(e.number));
    EXPECT_EQ(Scoped::second, static_cast<Scoped>(e.field));
    EXPECT_EQ(south, static_cast<Direction>(e.scoped));
    static_assert(!std::is_convertible_v<decltype((e.scoped)), int> &&
                  !std::is_convertible_v<decltype((e.number)), Scoped>);
    static_assert(!std::is_constructible_v<bool, decltype((e.scoped))>);
}

TEST(Property, ModifyingOperatorsWithoutBinaryOperator)
{
    WithoutBinaryOperator w;
    w.total += 2;
    w.checked += 2;
    ++w.checked;
    EXPECT_EQ(3, (w.checked++).number);
    EXPECT_EQ(4, w.checked().number);
    EXPECT_EQ(3, w.total().number);
    EXPECT_EQ(3, w.sets);
    w.text += 'b';
    w.text += "c";
    EXPECT_EQ("abc", w.text());

    // ++ is the operator of the value, not + 1
    ++w.cents;
    w.cents++;
    EXPECT_EQ(2, w.cents().count);
}

TEST(Property, ModifyingOperatorsCallAccessorsOnce)
{
    AccessorCalls c;
    const auto expect_one_call_each = [&c] {
        EXPECT_EQ(1, c.gets);
        EXPECT_EQ(1, c.sets);
        c.gets = c.sets = 0;
    };
    c.number += 2;
    expect_one_call_each();
    ++c.number;
    expect_one_call_each();
    --c.number;
    expect_one_call_each();
    EXPECT_EQ(3, c.number++);
    expect_one_call_each();
    EXPECT_EQ(4, c.number--);
    expect_one_call_each();
    EXPECT_EQ(3, c.number_);
}

TEST(AutoProperty, SetterOfAnotherType)
{
    Label l;
    static_assert(!std::is_assignable_v<decltype(l.text)&, std::string>);
    static_assert(!appendable<decltype(Label::text)>);
    static_assert(appendable<decltype(Automatic::text)>);
    l.text = "abc";
    EXPECT_EQ(1, l.calls);
    EXPECT_EQ("abc", l.text());
}

TEST(AutoProperty, OperatorsOfTheValue)
{
    static_assert(!modifiable_by_increment<decltype(Values::flag)>);
    static_assert(modifiable_by_increment<decltype(Automatic::number)>);
    Automatic a;
    a.text += std::string_view("!");
    EXPECT_EQ("none!", a.text());
    a.opt = 3;
    EXPECT_EQ(3, *a.opt);

    Trivial from{.a = 7};
    Trivial to{.a = from.a(), .b = from.a};
    EXPECT_EQ(7, to.b());
}

#if defined(__cpp_lib_expected)
TEST(Property, ComparisonOfExpected)
{
    Expected e;
    const std::expected<int, std::string> error = std::unexpected("error");
    EXPECT_TRUE(e.value == 42 && 42 == e.value && e.value != 0 && e.value != error);
    e.value = error;
    EXPECT_TRUE(e.value == error && error == e.value);

    EXPECT_TRUE(e.reference == 42 && 42 == e.reference && e.reference != error && error != e.reference);
    e.value_ = error;
    std::expected<int, std::string> mutable_error = error;
    EXPECT_TRUE(e.reference == error && error == e.reference && !(e.reference != error));
    EXPECT_TRUE(e.reference == mutable_error && mutable_error == e.reference && e.copy == error);
    const std::expected<long, std::string> other_error = error;
    EXPECT_TRUE(e.reference == other_error && other_error == e.reference);
    EXPECT_TRUE(e.value == other_error && other_error == e.value);
    EXPECT_TRUE(e.limited == error && error == e.limited);
    const Expected constant = e;
    EXPECT_TRUE(constant.limited == error && error == constant.limited);
    EXPECT_TRUE(constant.reference == error && constant.value == error && error == constant.value);
}
#endif

TEST(AutoProperty, Setter)
{
    Values v;
    v.clamped = 50;
    EXPECT_EQ(10, v.clamped());
    v.clamped = 3;
    v.clamped += 100;
    EXPECT_EQ(10, v.clamped());
    v.clamped = v.bits;
    EXPECT_EQ(8, v.clamped());
}
// NOLINTEND
