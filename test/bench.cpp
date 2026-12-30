#include <benchmark/benchmark.h>
#include "cpp_property.hpp"

class A
{
    double num_ = 0;

public:
    prop_get(num)->const double& { return num_; }
    prop_set(num) { num_ = value; }

    double prop_auto(automatic) = 0;

    double prop_auto(checked) = 0;
    prop_set(checked) { field = value < 0 ? 0 : value; }

    [[nodiscard]] const auto& get_num() const { return num_; }
    void set_num(auto value) { num_ = value; }
};

volatile double tmp;
auto a = A();
auto b = A();

void get_num(benchmark::State& state)
{
    for (auto _ : state) tmp = a.num;
}
void get_automatic(benchmark::State& state)
{
    for (auto _ : state) tmp = a.automatic;
}
void get_function(benchmark::State& state)
{
    for (auto _ : state) tmp = a.get_num();
}
void set_num(benchmark::State& state)
{
    for (auto _ : state) a.num = tmp;
}
void set_automatic(benchmark::State& state)
{
    for (auto _ : state) a.automatic = tmp;
}
void set_checked(benchmark::State& state)
{
    for (auto _ : state) a.checked = tmp;
}
void assign_property(benchmark::State& state)
{
    for (auto _ : state)
    {
        a.num = b.num;
        benchmark::ClobberMemory();
    }
}
void assign_object(benchmark::State& state)
{
    for (auto _ : state)
    {
        a = b;
        benchmark::ClobberMemory();
    }
}
void set_function(benchmark::State& state)
{
    for (auto _ : state) a.set_num(tmp);
}

BENCHMARK(get_num);
BENCHMARK(get_automatic);
BENCHMARK(get_function);
BENCHMARK(set_num);
BENCHMARK(set_automatic);
BENCHMARK(set_checked);
BENCHMARK(assign_property);
BENCHMARK(assign_object);
BENCHMARK(set_function);

BENCHMARK_MAIN();
