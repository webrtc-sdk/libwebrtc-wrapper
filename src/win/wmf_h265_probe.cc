// Copyright 2026 libwebrtc project authors. All rights reserved.
// SPDX-License-Identifier: BSD-3-Clause

#include "wmf_h265_probe.h"

#include <windows.h>

#include <utility>

namespace webrtc {

struct WmfH265Probe::Work {
  static void CALLBACK Run(PTP_CALLBACK_INSTANCE instance, void* context) {
    std::unique_ptr<Work> work(static_cast<Work*>(context));
    // The DLL may be released while MFTEnumEx is still waiting for Windows.
    FreeLibraryWhenCallbackReturns(instance, work->module);
    CallbackMayRunLong(instance);
    work->result->store(work->probe() ? Result::kSupported
                                      : Result::kUnavailable);
  }

  std::function<bool()> probe;
  std::shared_ptr<std::atomic<Result>> result;
  HMODULE module;
};

WmfH265Probe::WmfH265Probe(std::function<bool()> probe)
    : result_(std::make_shared<std::atomic<Result>>(Result::kPending)) {
  HMODULE module = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                          reinterpret_cast<LPCWSTR>(&Work::Run), &module)) {
    result_->store(Result::kUnavailable);
    return;
  }

  auto* work = new Work{std::move(probe), result_, module};
  if (!TrySubmitThreadpoolCallback(&Work::Run, work, nullptr)) {
    delete work;
    FreeLibrary(module);
    result_->store(Result::kUnavailable);
  }
}

std::optional<bool> WmfH265Probe::result() const {
  const Result state = result_->load();
  if (state == Result::kPending)
    return std::nullopt;
  return state == Result::kSupported;
}

}  // namespace webrtc
