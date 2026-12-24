#include "bbcore/concurrency/Channel.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <vector>

using bbcore::Channel;

TEST(ChannelTest, UnboundedFifo) {
    Channel<int> channel;
    EXPECT_EQ(channel.capacity(), 0u);
    EXPECT_FALSE(channel.isClosed());

    EXPECT_TRUE(channel.send(1));
    EXPECT_TRUE(channel.send(2));
    EXPECT_TRUE(channel.trySend(3));
    EXPECT_EQ(channel.size(), 3u);

    Optional<int> first = channel.recv();
    ASSERT_TRUE(first);
    EXPECT_EQ(*first, 1);

    Optional<int> second = channel.tryRecv();
    ASSERT_TRUE(second);
    EXPECT_EQ(*second, 2);

    EXPECT_TRUE(channel.send(4));
    Optional<int> third = channel.recv();
    ASSERT_TRUE(third);
    EXPECT_EQ(*third, 3);
    Optional<int> fourth = channel.recv();
    ASSERT_TRUE(fourth);
    EXPECT_EQ(*fourth, 4);
    EXPECT_FALSE(channel.tryRecv());
}

TEST(ChannelTest, BoundedBlocksSenderUntilSpace) {
    Channel<int> channel(1);
    EXPECT_TRUE(channel.send(1));
    EXPECT_FALSE(channel.trySend(2));

    std::atomic<bool> senderStarted(false);
    std::atomic<bool> senderReturned(false);
    std::atomic<bool> senderSucceeded(false);
    std::thread producer([&]() {
        senderStarted.store(true, std::memory_order_release);
        const bool sent = channel.send(2);
        senderSucceeded.store(sent, std::memory_order_release);
        senderReturned.store(true, std::memory_order_release);
    });

    while (!senderStarted.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    EXPECT_FALSE(senderReturned.load(std::memory_order_acquire));

    Optional<int> first = channel.recv();
    ASSERT_TRUE(first);
    EXPECT_EQ(*first, 1);

    producer.join();
    EXPECT_TRUE(senderSucceeded.load());
    Optional<int> second = channel.recv();
    ASSERT_TRUE(second);
    EXPECT_EQ(*second, 2);
}

TEST(ChannelTest, CloseDrainsQueuedItemsThenReturnsNullOpt) {
    Channel<int> channel(2);
    EXPECT_TRUE(channel.send(1));
    EXPECT_TRUE(channel.send(2));
    EXPECT_TRUE(channel.close());
    EXPECT_TRUE(channel.isClosed());
    EXPECT_FALSE(channel.close());
    EXPECT_FALSE(channel.send(3));
    EXPECT_FALSE(channel.trySend(3));

    Optional<int> first = channel.recv();
    ASSERT_TRUE(first);
    EXPECT_EQ(*first, 1);
    Optional<int> second = channel.recv();
    ASSERT_TRUE(second);
    EXPECT_EQ(*second, 2);
    EXPECT_FALSE(channel.recv());
    EXPECT_FALSE(channel.recvFor(std::chrono::milliseconds(10)));
}

TEST(ChannelTest, CloseWakesBlockedReceiver) {
    Channel<int> channel;
    std::atomic<bool> started(false);
    bool received = true;

    std::thread consumer([&]() {
        started.store(true, std::memory_order_release);
        Optional<int> value = channel.recv();
        received = static_cast<bool>(value);
    });

    while (!started.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_TRUE(channel.close());
    consumer.join();
    EXPECT_FALSE(received);
}

TEST(ChannelTest, CloseWakesBlockedSender) {
    Channel<int> channel(1);
    EXPECT_TRUE(channel.send(0));
    std::atomic<bool> started(false);
    bool sent = true;

    std::thread producer([&]() {
        started.store(true, std::memory_order_release);
        sent = channel.send(1);
    });

    while (!started.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_TRUE(channel.close());
    producer.join();
    EXPECT_FALSE(sent);

    Optional<int> remaining = channel.recv();
    ASSERT_TRUE(remaining);
    EXPECT_EQ(*remaining, 0);
}

TEST(ChannelTest, TimedOperationsTimeout) {
    Channel<int> channel(1);
    EXPECT_TRUE(channel.send(1));

    const auto begin = std::chrono::steady_clock::now();
    EXPECT_FALSE(channel.sendFor(2, std::chrono::milliseconds(20)));
    EXPECT_FALSE(channel.sendUntil(2, std::chrono::steady_clock::now() + std::chrono::milliseconds(20)));
    const auto elapsed = std::chrono::steady_clock::now() - begin;
    EXPECT_LT(elapsed, std::chrono::seconds(2));

    EXPECT_TRUE(channel.tryRecv());

    const auto recvBegin = std::chrono::steady_clock::now();
    EXPECT_FALSE(channel.recvFor(std::chrono::milliseconds(20)));
    EXPECT_FALSE(channel.recvUntil(std::chrono::steady_clock::now() + std::chrono::milliseconds(20)));
    const auto recvElapsed = std::chrono::steady_clock::now() - recvBegin;
    EXPECT_LT(recvElapsed, std::chrono::seconds(2));

    // Timed operations succeed once the channel becomes ready.
    std::thread lateSender([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        channel.send(7);
    });
    Optional<int> value = channel.recvFor(std::chrono::seconds(5));
    ASSERT_TRUE(value);
    EXPECT_EQ(*value, 7);
    lateSender.join();
}

TEST(ChannelTest, MoveOnlyValues) {
    Channel<std::unique_ptr<int>> channel;
    EXPECT_TRUE(channel.send(std::unique_ptr<int>(new int(9))));
    Optional<std::unique_ptr<int>> value = channel.recv();
    ASSERT_TRUE(value);
    ASSERT_TRUE(*value != nullptr);
    EXPECT_EQ(**value, 9);
}

TEST(ChannelTest, MultiProducerMultiConsumer) {
    constexpr int kProducers = 4;
    constexpr int kItemsPerProducer = 50;
    Channel<int> channel(8);
    std::atomic<int> receivedCount(0);
    std::atomic<int> sum(0);

    std::vector<std::thread> consumers;
    for (int c = 0; c < kProducers; ++c) {
        consumers.emplace_back([&]() {
            for (;;) {
                Optional<int> item = channel.recv();
                if (!item) {
                    return;
                }
                receivedCount.fetch_add(1, std::memory_order_relaxed);
                sum.fetch_add(*item, std::memory_order_relaxed);
            }
        });
    }

    std::vector<std::thread> producers;
    for (int p = 0; p < kProducers; ++p) {
        producers.emplace_back([&, p]() {
            for (int i = 0; i < kItemsPerProducer; ++i) {
                EXPECT_TRUE(channel.send(p * 100 + i));
            }
        });
    }
    for (auto& producer : producers) {
        producer.join();
    }
    channel.close();
    for (auto& consumer : consumers) {
        consumer.join();
    }

    constexpr int kTotal = kProducers * kItemsPerProducer;
    EXPECT_EQ(receivedCount.load(), kTotal);
    int expected = 0;
    for (int p = 0; p < kProducers; ++p) {
        for (int i = 0; i < kItemsPerProducer; ++i) {
            expected += p * 100 + i;
        }
    }
    EXPECT_EQ(sum.load(), expected);
}
