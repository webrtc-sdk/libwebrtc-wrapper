// Copyright 2026 libwebrtc project authors. All rights reserved.
// SPDX-License-Identifier: BSD-3-Clause

#ifndef LIB_WEBRTC_WIN_WMF_H265_PROBE_H_
#define LIB_WEBRTC_WIN_WMF_H265_PROBE_H_

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace webrtc {

// A one-shot Media Foundation capability probe. Pending work may outlive the
// caller. Reading the result and destroying the probe never wait for Windows.
class WmfH265Probe {
 public:
  explicit WmfH265Probe(std::function<bool()> probe);

  std::optional<bool> result() const;

 private:
  enum class Result { kPending, kUnavailable, kSupported };
  struct Work;

  std::shared_ptr<std::atomic<Result>> result_;
};

}  // namespace webrtc

#endif  // LIB_WEBRTC_WIN_WMF_H265_PROBE_H_
