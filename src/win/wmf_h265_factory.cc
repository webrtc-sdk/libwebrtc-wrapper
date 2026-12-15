// Copyright 2024 libwebrtc project authors. All rights reserved.
// SPDX-License-Identifier: BSD-3-Clause

#include "src/win/wmf_h265_factory.h"

#include <algorithm>

#include "absl/strings/match.h"
#include "api/environment/environment.h"
#include "api/video_codecs/sdp_video_format.h"
#include "media/base/media_constants.h"
#include "media/engine/simulcast_encoder_adapter.h"
#include "rtc_base/logging.h"
#include "src/win/wmf_h265_decoder.h"
#include "src/win/wmf_h265_encoder.h"
#include "src/win/wmf_h265_probe.h"

namespace webrtc {

namespace {

SdpVideoFormat H265Format() {
  return SdpVideoFormat(kH265CodecName,
                        {{"profile-id", "1"},    // Main profile
                         {"tier-flag", "0"},      // Main tier
                         {"level-id", "120"}});  // Level 4.0
}

const WmfH265Probe& EncoderProbe() {
  static const WmfH265Probe probe(WmfH265Encoder::IsSupported);
  return probe;
}

const WmfH265Probe& DecoderProbe() {
  static const WmfH265Probe probe(WmfH265Decoder::IsSupported);
  return probe;
}

// ------- Encoder factory -------

class WmfH265VideoEncoderFactory : public VideoEncoderFactory {
 public:
  explicit WmfH265VideoEncoderFactory(
      std::unique_ptr<VideoEncoderFactory> builtin)
      : builtin_(std::move(builtin)), probe_(EncoderProbe()) {}

  std::unique_ptr<VideoEncoder> Create(const Environment& env,
                                       const SdpVideoFormat& format) override {
    if (probe_.result().value_or(false) &&
        absl::EqualsIgnoreCase(format.name, kH265CodecName)) {
      VideoCodec codec;
      codec.codecType = kVideoCodecH265;
      auto encoder = WmfH265Encoder::Create(codec);
      if (encoder) {
        return encoder;
      }
      RTC_LOG(LS_WARNING)
          << "Failed to create WMF H.265 encoder, no fallback available.";
      return nullptr;
    }
    return builtin_->Create(env, format);
  }

  std::vector<SdpVideoFormat> GetSupportedFormats() const override {
    auto formats = builtin_->GetSupportedFormats();
    if (probe_.result().value_or(false))
      formats.push_back(H265Format());
    return formats;
  }

  CodecSupport QueryCodecSupport(
      const SdpVideoFormat& format,
      std::optional<std::string> scalability_mode) const override {
    if (probe_.result().value_or(false) &&
        absl::EqualsIgnoreCase(format.name, kH265CodecName)) {
      return {.is_supported = true, .is_power_efficient = true};
    }
    return builtin_->QueryCodecSupport(format, scalability_mode);
  }

 private:
  std::unique_ptr<VideoEncoderFactory> builtin_;
  const WmfH265Probe& probe_;
};

// ------- Decoder factory -------

class WmfH265VideoDecoderFactory : public VideoDecoderFactory {
 public:
  explicit WmfH265VideoDecoderFactory(
      std::unique_ptr<VideoDecoderFactory> builtin)
      : builtin_(std::move(builtin)), probe_(DecoderProbe()) {}

  std::unique_ptr<VideoDecoder> Create(const Environment& env,
                                       const SdpVideoFormat& format) override {
    if (probe_.result().value_or(false) &&
        absl::EqualsIgnoreCase(format.name, kH265CodecName)) {
      auto decoder = WmfH265Decoder::Create();
      if (decoder) {
        return decoder;
      }
      RTC_LOG(LS_WARNING)
          << "Failed to create WMF H.265 decoder, no fallback available.";
      return nullptr;
    }
    return builtin_->Create(env, format);
  }

  std::vector<SdpVideoFormat> GetSupportedFormats() const override {
    auto formats = builtin_->GetSupportedFormats();
    if (probe_.result().value_or(false))
      formats.push_back(H265Format());
    return formats;
  }

  CodecSupport QueryCodecSupport(
      const SdpVideoFormat& format,
      bool reference_scaling) const override {
    if (probe_.result().value_or(false) &&
        absl::EqualsIgnoreCase(format.name, kH265CodecName)) {
      return {.is_supported = true, .is_power_efficient = true};
    }
    return builtin_->QueryCodecSupport(format, reference_scaling);
  }

 private:
  std::unique_ptr<VideoDecoderFactory> builtin_;
  const WmfH265Probe& probe_;
};

}  // namespace

std::unique_ptr<VideoEncoderFactory> CreateWmfH265EncoderFactory(
    std::unique_ptr<VideoEncoderFactory> builtin) {
  return std::make_unique<WmfH265VideoEncoderFactory>(std::move(builtin));
}

std::unique_ptr<VideoDecoderFactory> CreateWmfH265DecoderFactory(
    std::unique_ptr<VideoDecoderFactory> builtin) {
  return std::make_unique<WmfH265VideoDecoderFactory>(std::move(builtin));
}

void AppendWmfH265Capability(RtpCapabilities& capabilities, bool decoding) {
  const auto& probe = decoding ? DecoderProbe() : EncoderProbe();
  if (!probe.result().value_or(false) ||
      std::any_of(capabilities.codecs.begin(), capabilities.codecs.end(),
                  [](const RtpCodecCapability& codec) {
                    return absl::EqualsIgnoreCase(codec.name, kH265CodecName);
                  })) {
    return;
  }

  // The core factory snapshots codec capabilities at creation. Its peer
  // connections build their own codec lists, so publish late HEVC support here
  // as well for callers choosing preferences for a new connection.
  auto format = H265Format();
  RtpCodecCapability codec;
  codec.kind = MediaType::VIDEO;
  codec.name = std::move(format.name);
  codec.clock_rate = kVideoCodecClockrate;
  codec.parameters = std::move(format.parameters);
  capabilities.codecs.push_back(std::move(codec));
}

}  // namespace webrtc
