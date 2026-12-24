#include <bbcore/stdx/Result.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

using IntResult = bbcore::Result<int, std::string>;

} // namespace

TEST(ResultTest, OkCarriesValue) {
    IntResult result = IntResult::Ok(42);

    EXPECT_TRUE(result.isOk());
    EXPECT_FALSE(result.isErr());
    EXPECT_EQ(42, result.value());
    EXPECT_EQ(42, result.unwrap());
}

TEST(ResultTest, ErrCarriesError) {
    IntResult result = IntResult::Err(std::string("boom"));

    EXPECT_TRUE(result.isErr());
    EXPECT_FALSE(result.isOk());
    EXPECT_EQ("boom", result.error());
    EXPECT_EQ("boom", result.unwrapErr());
    EXPECT_EQ(-1, result.unwrapOr(-1));
}

TEST(ResultTest, UnwrapOrKeepsValueWhenOk) {
    IntResult result = IntResult::Ok(5);

    EXPECT_EQ(5, result.unwrapOr(-1));
}

TEST(ResultTest, MapTransformsValue) {
    auto doubled = IntResult::Ok(21).map([](int value) { return value * 2; });

    ASSERT_TRUE(doubled.isOk());
    EXPECT_EQ(42, doubled.value());

    auto failed = IntResult::Err(std::string("nope")).map([](int value) { return value * 2; });

    ASSERT_TRUE(failed.isErr());
    EXPECT_EQ("nope", failed.error());
}

TEST(ResultTest, MapCanReturnVoid) {
    auto result = IntResult::Ok(1).map([](int) {});

    EXPECT_TRUE(result.isOk());
    result.unwrap();
}

TEST(ResultTest, MapErrTransformsError) {
    auto kept = IntResult::Ok(1).mapErr([](const std::string& error) {
        return error.size();
    });

    ASSERT_TRUE(kept.isOk());
    EXPECT_EQ(1, kept.value());

    auto mapped = IntResult::Err(std::string("abc")).mapErr([](const std::string& error) {
        return error.size();
    });

    ASSERT_TRUE(mapped.isErr());
    EXPECT_EQ(3u, mapped.error());
}

TEST(ResultTest, AndThenChainsAndPropagates) {
    auto chained = IntResult::Ok(20).andThen([](int value) {
        return IntResult::Ok(value + 22);
    });

    ASSERT_TRUE(chained.isOk());
    EXPECT_EQ(42, chained.value());

    auto stopped = IntResult::Err(std::string("stop")).andThen([](int value) {
        return IntResult::Ok(value);
    });

    ASSERT_TRUE(stopped.isErr());
    EXPECT_EQ("stop", stopped.error());
}

TEST(ResultTest, CopyIsIndependent) {
    IntResult original = IntResult::Ok(1);
    IntResult copy = original;
    copy.value() = 2;

    EXPECT_EQ(1, original.value());
    EXPECT_EQ(2, copy.value());

    IntResult failed = IntResult::Err(std::string("first"));
    IntResult failedCopy = failed;
    failedCopy.error() = "second";

    EXPECT_EQ("first", failed.error());
    EXPECT_EQ("second", failedCopy.error());
}

TEST(ResultTest, MoveCarriesState) {
    IntResult original = IntResult::Ok(9);
    IntResult moved = std::move(original);

    EXPECT_EQ(9, moved.value());
}

TEST(ResultTest, AssignmentSwitchesState) {
    IntResult result = IntResult::Ok(1);

    result = IntResult::Err(std::string("assigned"));
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ("assigned", result.error());

    result = IntResult::Ok(3);
    ASSERT_TRUE(result.isOk());
    EXPECT_EQ(3, result.value());
}

TEST(ResultTest, SupportsMoveOnlyValues) {
    using PointerResult = bbcore::Result<std::unique_ptr<int>, int>;

    PointerResult result = PointerResult::Ok(std::unique_ptr<int>(new int(7)));

    ASSERT_TRUE(result.isOk());
    ASSERT_NE(nullptr, result.value().get());
    EXPECT_EQ(7, *result.value());

    PointerResult moved = std::move(result);
    EXPECT_EQ(7, *moved.value());
}

TEST(ResultTest, VoidOkAndErr) {
    using VoidResult = bbcore::Result<void, std::string>;

    VoidResult ok = VoidResult::Ok();
    EXPECT_TRUE(ok.isOk());
    ok.unwrap();

    VoidResult failed = VoidResult::Err("bad");
    ASSERT_TRUE(failed.isErr());
    EXPECT_EQ("bad", failed.error());
    EXPECT_EQ("bad", failed.unwrapErr());
}

TEST(ResultTest, VoidMapProducesValue) {
    using VoidResult = bbcore::Result<void, std::string>;

    auto mapped = VoidResult::Ok().map([] { return 3; });

    ASSERT_TRUE(mapped.isOk());
    EXPECT_EQ(3, mapped.value());

    auto failed = VoidResult::Err("bad").map([] { return 3; });

    ASSERT_TRUE(failed.isErr());
    EXPECT_EQ("bad", failed.error());
}

TEST(ResultTest, VoidAndThenChains) {
    using VoidResult = bbcore::Result<void, std::string>;

    auto chained = VoidResult::Ok().andThen([] {
        return IntResult::Ok(41);
    });

    ASSERT_TRUE(chained.isOk());
    EXPECT_EQ(41, chained.value());

    auto stopped = VoidResult::Err("stop").andThen([] {
        return IntResult::Ok(1);
    });

    ASSERT_TRUE(stopped.isErr());
    EXPECT_EQ("stop", stopped.error());
}

TEST(ResultTest, OkAndErrConvertToOptional) {
    IntResult ok = IntResult::Ok(7);

    Optional<int> value = ok.ok();
    ASSERT_TRUE(value.hasValue());
    EXPECT_EQ(7, value.value());
    EXPECT_FALSE(ok.err().hasValue());

    IntResult failed = IntResult::Err(std::string("bad"));
    EXPECT_FALSE(failed.ok().hasValue());

    Optional<std::string> error = failed.err();
    ASSERT_TRUE(error.hasValue());
    EXPECT_EQ("bad", error.value());
}

TEST(ResultTest, ExpectReturnsValueOrThrows) {
    IntResult ok = IntResult::Ok(11);
    EXPECT_EQ(11, ok.expect("value"));

    IntResult failed = IntResult::Err(std::string("boom"));
    bool threw = false;
    try {
        (void)failed.expect("loading config");
    } catch (const std::runtime_error& error) {
        threw = true;
        EXPECT_EQ(std::string("loading config: boom"), error.what());
    }
    EXPECT_TRUE(threw);
}

TEST(ResultTest, ExpectErrReturnsErrorOrThrows) {
    IntResult failed = IntResult::Err(std::string("bad"));
    EXPECT_EQ("bad", failed.expectErr("value"));

    IntResult ok = IntResult::Ok(3);
    bool threw = false;
    try {
        (void)ok.expectErr("checking");
    } catch (const std::runtime_error& error) {
        threw = true;
        EXPECT_EQ(std::string("checking: 3"), error.what());
    }
    EXPECT_TRUE(threw);
}

TEST(ResultTest, UnwrapOrElseUsesErrorWhenErr) {
    EXPECT_EQ(5, IntResult::Ok(5).unwrapOrElse([](const std::string&) { return -1; }));

    EXPECT_EQ(3, IntResult::Err(std::string("abc")).unwrapOrElse(
                     [](const std::string& error) { return static_cast<int>(error.size()); }));
}

TEST(ResultTest, IsOkAndAndIsErrAnd) {
    IntResult ok = IntResult::Ok(4);
    EXPECT_TRUE(ok.isOkAnd([](int value) { return value % 2 == 0; }));
    EXPECT_FALSE(ok.isOkAnd([](int value) { return value > 10; }));
    EXPECT_FALSE(ok.isErrAnd([](const std::string&) { return true; }));

    IntResult failed = IntResult::Err(std::string("boom"));
    EXPECT_FALSE(failed.isOkAnd([](int) { return true; }));
    EXPECT_TRUE(failed.isErrAnd([](const std::string& error) { return error == "boom"; }));
    EXPECT_FALSE(failed.isErrAnd([](const std::string& error) { return error.empty(); }));
}

TEST(ResultTest, MapOrFallsBackOnErr) {
    EXPECT_EQ(8, IntResult::Ok(4).mapOr(0, [](int value) { return value * 2; }));
    EXPECT_EQ(0, IntResult::Err(std::string("x")).mapOr(0, [](int value) { return value * 2; }));
}

TEST(ResultTest, OrElseRecoversFromErr) {
    auto kept = IntResult::Ok(1).orElse([](const std::string&) { return IntResult::Ok(99); });
    ASSERT_TRUE(kept.isOk());
    EXPECT_EQ(1, kept.value());

    auto recovered = IntResult::Err(std::string("missing")).orElse([](const std::string& error) {
        return IntResult::Ok(static_cast<int>(error.size()));
    });
    ASSERT_TRUE(recovered.isOk());
    EXPECT_EQ(7, recovered.value());
}

TEST(ResultTest, VoidErrExpectErrAndOrElse) {
    using VoidResult = bbcore::Result<void, std::string>;

    EXPECT_FALSE(VoidResult::Ok().err().hasValue());

    Optional<std::string> error = VoidResult::Err("bad").err();
    ASSERT_TRUE(error.hasValue());
    EXPECT_EQ("bad", error.value());

    EXPECT_EQ("bad", VoidResult::Err("bad").expectErr("ctx"));

    // expect() is the symmetric member: Ok passes through, Err throws.
    VoidResult::Ok().expect("ctx");
    bool expectThrew = false;
    try {
        VoidResult::Err("bad").expect("ctx");
    } catch (const std::runtime_error& exception) {
        expectThrew = true;
        EXPECT_EQ(std::string("ctx: bad"), exception.what());
    }
    EXPECT_TRUE(expectThrew);

    bool threw = false;
    try {
        (void)VoidResult::Ok().expectErr("ctx");
    } catch (const std::runtime_error& exception) {
        threw = true;
        EXPECT_EQ(std::string("ctx: result is Ok"), exception.what());
    }
    EXPECT_TRUE(threw);

    EXPECT_TRUE(VoidResult::Ok().isOkAnd([] { return true; }));
    EXPECT_FALSE(VoidResult::Ok().isErrAnd([](const std::string&) { return true; }));
    EXPECT_TRUE(VoidResult::Err("bad").isErrAnd(
        [](const std::string& text) { return text == "bad"; }));

    auto recovered = VoidResult::Err("bad").orElse([](const std::string&) {
        return VoidResult::Ok();
    });
    EXPECT_TRUE(recovered.isOk());
}
