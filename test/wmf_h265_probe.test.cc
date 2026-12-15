// Copyright 2026 libwebrtc project authors. All rights reserved.
// SPDX-License-Identifier: BSD-3-Clause

#include <chrono>
#include <future>
#include <memory>
#include <thread>

#include "../src/win/wmf_h265_probe.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

using namespace std::chrono_literals;

TEST(WmfH265Probe, ReturnsWhileDetectionIsBlockedAndPublishesItsResult) {
  for (bool supported : {false, true}) {
    auto entered = std::make_shared<std::promise<std::thread::id>>();
    auto worker = entered->get_future();
    std::promise<void> release;
    auto gate = release.get_future().share();

    WmfH265Probe probe([entered, gate, supported] {
      entered->set_value(std::this_thread::get_id());
      return gate.wait_for(5s) == std::future_status::ready && supported;
    });

    ASSERT_EQ(worker.wait_for(5s), std::future_status::ready);
    EXPECT_NE(worker.get(), std::this_thread::get_id());
    EXPECT_FALSE(probe.result().has_value());
    release.set_value();

    const auto deadline = std::chrono::steady_clock::now() + 5s;
    for (; !probe.result() && std::chrono::steady_clock::now() < deadline;) {
      std::this_thread::sleep_for(1ms);
    }
    EXPECT_EQ(probe.result(), supported);
  }
}

}  // namespace
}  // namespace webrtc
