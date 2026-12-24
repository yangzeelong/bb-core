#include "bbcore/stdx/Weak.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <utility>

using namespace bbcore;

namespace {

struct Base {
    int value;
    explicit Base(int v = 0) : value(v) {}
    virtual ~Base() {}
};

struct Derived : Base {
    explicit Derived(int v = 0) : Base(v) {}
};

} // namespace

TEST(WeakTest, DefaultIsExpiredAndLocksToNull) {
    Weak<int> weak;
    EXPECT_TRUE(weak.expired());
    EXPECT_EQ(weak.lock(), nullptr);
    EXPECT_EQ(weak.useCount(), 0);

    Weak<Base> baseWeak;
    EXPECT_TRUE(baseWeak.expired());
    EXPECT_FALSE(static_cast<bool>(baseWeak.lock()));
}

TEST(WeakTest, ObservesSharedObjectAndExpires) {
    std::shared_ptr<int> owner(new int(42));
    Weak<int> weak(owner);
    EXPECT_FALSE(weak.expired());
    EXPECT_EQ(weak.useCount(), 1);

    {
        std::shared_ptr<int> locked = weak.lock();
        ASSERT_TRUE(locked != nullptr);
        EXPECT_EQ(*locked, 42);
        EXPECT_EQ(weak.useCount(), 2);
        EXPECT_EQ(locked.get(), owner.get());
    }
    EXPECT_EQ(weak.useCount(), 1);

    owner.reset();
    EXPECT_TRUE(weak.expired());
    EXPECT_EQ(weak.lock(), nullptr);
    EXPECT_EQ(weak.useCount(), 0);
}

TEST(WeakTest, AssignResetAndSwap) {
    std::shared_ptr<int> first(new int(1));
    std::shared_ptr<int> second(new int(2));
    Weak<int> weak;
    weak = first;
    EXPECT_FALSE(weak.expired());
    EXPECT_EQ(*weak.lock(), 1);

    Weak<int> other(second);
    weak.swap(other);
    EXPECT_EQ(*weak.lock(), 2);
    EXPECT_EQ(*other.lock(), 1);

    weak.reset();
    EXPECT_TRUE(weak.expired());
    EXPECT_EQ(other.useCount(), 1);

    weak = second;
    weak = second;
    EXPECT_EQ(weak.useCount(), 1);
}

TEST(WeakTest, ConvertsDerivedSharedPointerToBase) {
    std::shared_ptr<Derived> derived(new Derived(7));
    Weak<Base> base(derived);
    EXPECT_FALSE(base.expired());
    EXPECT_EQ(base.useCount(), 1);
    std::shared_ptr<Base> locked = base.lock();
    ASSERT_TRUE(locked != nullptr);
    EXPECT_EQ(locked->value, 7);
    EXPECT_EQ(locked.get(), static_cast<Base*>(derived.get()));
}
