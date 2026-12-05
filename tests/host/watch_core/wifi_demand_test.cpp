#include "watch_core/wifi_demand.hpp"

#include <gtest/gtest.h>

using namespace watch_core;

TEST(WifiDemand, OffByDefault) {
    WifiDemand d;
    EXPECT_FALSE(d.radio_on(0));
    EXPECT_FALSE(d.radio_on(100000));
}

TEST(WifiDemand, OnWhileRequestedThenLingers) {
    WifiDemand d(30000);
    d.request(WifiClient::Assistant);
    EXPECT_TRUE(d.radio_on(5000));
    d.release(WifiClient::Assistant, 10000);
    EXPECT_TRUE(d.radio_on(10000));
    EXPECT_TRUE(d.radio_on(39999));
    EXPECT_FALSE(d.radio_on(40000));
}

TEST(WifiDemand, StaysOnUntilLastClientReleases) {
    WifiDemand d(1000);
    d.request(WifiClient::TimeSync);
    d.request(WifiClient::Assistant);
    d.release(WifiClient::TimeSync, 0);
    EXPECT_TRUE(d.radio_on(50000));  // Nova still needs it
    d.release(WifiClient::Assistant, 50000);
    EXPECT_TRUE(d.radio_on(50500));
    EXPECT_FALSE(d.radio_on(51000));
}

TEST(WifiDemand, DoubleRequestNeedsOnlyOneRelease) {
    WifiDemand d(0);
    d.request(WifiClient::Assistant);
    d.request(WifiClient::Assistant);
    d.release(WifiClient::Assistant, 0);
    EXPECT_FALSE(d.radio_on(0));
    EXPECT_FALSE(d.wanted(WifiClient::Assistant));
}

TEST(WifiDemand, ReleaseWithoutRequestChangesNothing) {
    WifiDemand d(30000);
    d.release(WifiClient::TimeSync, 1000);
    EXPECT_FALSE(d.radio_on(1000));  // no phantom linger
}

TEST(WifiDemand, RequestDuringLingerKeepsItOn) {
    WifiDemand d(30000);
    d.request(WifiClient::Assistant);
    d.release(WifiClient::Assistant, 0);
    d.request(WifiClient::Assistant);
    EXPECT_TRUE(d.radio_on(100000));
    d.release(WifiClient::Assistant, 100000);
    EXPECT_TRUE(d.radio_on(129000));
    EXPECT_FALSE(d.radio_on(130000));
}

TEST(WifiDemand, WorksAcrossClockWrap) {
    WifiDemand d(30000);
    d.request(WifiClient::TimeSync);
    d.release(WifiClient::TimeSync, 0xFFFFF000u);
    EXPECT_TRUE(d.radio_on(0xFFFFF000u + 29000));  // wrapped past zero
    EXPECT_FALSE(d.radio_on(0xFFFFF000u + 30000));
}
