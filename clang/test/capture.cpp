#include <algorithm>
#include <functional>
#include <future>
#include <ranges>
#include <set>
#include <vector>

class C
{
  public:
    std::function<void()> f;
    // expected-error@+1 {{function parameter captured by reference, capture by value instead [coplugin:capture]}}
    C(unsigned id) : f([&]() { (void)id; }) {}
};

class D
{
  public:
    std::function<void()> f;
    // good
    D(unsigned id) : f([id]() { (void)id; }) {}
};

void f1()
{
    auto l1 = [](unsigned id) {
        // expected-error@+1 {{function parameter captured by reference, capture by value instead [coplugin:capture]}}
        std::function<void()> l2 = [&id]() {};
    };
}

void f2()
{
    auto l1 = [](unsigned id) {
        // good
        std::function<void()> l2 = [id]() {};
    };
}

void calledByStdAlgorithm(std::vector<int> const & v) {
    auto l1 = [&v](int id) {
        // good
        return std::any_of(v.begin(), v.end(), [&id](int i) { return i == id; });
    };
}

void calledByStdRangesAlgorithm(std::vector<int> const & v) {
    auto l1 = [&v](int id) {
        // good
        return std::ranges::any_of(v, [&id](int i) { return i == id; });
    };
}

void calledThroughVariable(std::set<int> & s) {
    auto l1 = [&s](int id) {
        // good
        auto const matches = [&id](int i) { return i == id; };
        std::erase_if(s, matches);
        return matches(0);
    };
}

void calledInPlace() {
    auto l1 = [](int id) {
        // good
        return [&id]() { return id; }();
    };
}

template<typename T> void calledByStdAlgorithmInTemplate(std::vector<T> const & v) {
    auto l1 = [&v](T id) {
        // good
        return std::any_of(v.begin(), v.end(), [&id](T i) { return i == id; });
    };
}

void storedInStdFunction(std::function<void()> & f) {
    auto l1 = [&f](int id) {
        // expected-error@+1 {{function parameter captured by reference, capture by value instead [coplugin:capture]}}
        f = [&id]() { (void)id; };
    };
}

void storedThroughVariable(std::function<void()> & f) {
    auto l1 = [&f](int id) {
        // expected-error@+1 {{function parameter captured by reference, capture by value instead [coplugin:capture]}}
        auto const l2 = [&id]() { (void)id; };
        l2();
        f = l2;
    };
}

void storedThroughOtherLambda(std::function<void()> & f) {
    auto l1 = [&f](int id) {
        // expected-error@+1 {{function parameter captured by reference, capture by value instead [coplugin:capture]}}
        auto const l2 = [&id]() { (void)id; };
        f = [&l2]() { l2(); };
    };
}

void storedByStdAsync() {
    auto l1 = [](int id) {
        // expected-error@+1 {{function parameter captured by reference, capture by value instead [coplugin:capture]}}
        return std::async([&id]() { return id; });
    };
}

void storedByStdRangesView(std::vector<int> const & v) {
    auto l1 = [&v](int id) {
        // expected-error@+1 {{function parameter captured by reference, capture by value instead [coplugin:capture]}}
        return v | std::views::filter([&id](int i) { return i == id; });
    };
}

void suppressed(std::function<void()> & f) {
    auto l1 = [&f](int id) {
        // good [-coplugin:capture]
        f = [&id]() { (void)id; };
    };
}

void suppressedOnSameLine(std::function<void()> & f) {
    auto l1 = [&f](int id) {
        // good
        f = /* [-coplugin:capture] */ [&id]() { (void)id; };
    };
}

void suppressedBySeveralLines(std::function<void()> & f) {
    auto l1 = [&f](int id) {
        /* good [-coplugin:capture]
           (in a comment that spans several lines)
         */
        f = [&id]() { (void)id; };
    };
}

void suppressedTooEarly(std::function<void()> & f) {
    auto l1 = [&f](int id) {
        // [-coplugin:capture]
        // expected-error@+1 {{function parameter captured by reference, capture by value instead [coplugin:capture]}}
        f = [&id]() { (void)id; };
    };
}

int main() { C c(0); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
