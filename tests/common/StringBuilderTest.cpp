#include "bbcore/common/StringBuilder.hpp"

#include <gtest/gtest.h>

#include <string>

using bbcore::common::StringBuilder;

TEST(StringBuilderTest, AppendChainsAndRenders) {
    StringBuilder builder;
    EXPECT_TRUE(builder.empty());
    builder.append("value").append('=').append(42).append(", ok=").append(true);
    EXPECT_EQ(builder.str(), "value=42, ok=1");
    EXPECT_EQ(builder.size(), 14u);
    EXPECT_FALSE(builder.empty());
}

TEST(StringBuilderTest, AppendLineAndNullPointer) {
    StringBuilder builder;
    builder.appendLine("first").appendLine(2).appendLine();
    builder.append(static_cast<const char*>(nullptr));
    EXPECT_EQ(builder.str(), "first\n2\n\n");
}

TEST(StringBuilderTest, TakeAndClear) {
    StringBuilder builder;
    builder.append("abc");
    EXPECT_EQ(builder.take(), "abc");
    EXPECT_TRUE(builder.empty());
    EXPECT_EQ(builder.size(), 0u);
    EXPECT_EQ(builder.str(), "");

    builder.append("xyz");
    builder.clear();
    EXPECT_TRUE(builder.empty());
    EXPECT_EQ(builder.str(), "");
}
