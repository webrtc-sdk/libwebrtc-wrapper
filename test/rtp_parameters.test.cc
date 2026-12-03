#include "libwebrtc.h"
#include "rtc_mediaconstraints.h"
#include "rtc_peerconnection.h"
#include "rtc_peerconnection_factory.h"
#include "rtc_rtp_parameters.h"
#include "rtc_rtp_sender.h"
#include "rtc_rtp_transceiver.h"
#include "test/gtest.h"

namespace {

using libwebrtc::LibWebRTC;
using libwebrtc::RTCFecProtectionMode;
using libwebrtc::RTCMediaType;
using libwebrtc::RTCRtpFecProtection;
using libwebrtc::scoped_refptr;

class FecProtectionTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(LibWebRTC::Initialize());
    factory_ = LibWebRTC::CreateRTCPeerConnectionFactory();
    ASSERT_TRUE(factory_.get() != nullptr);
    ASSERT_TRUE(factory_->Initialize());
    libwebrtc::RTCConfiguration config{};
    pc_ = factory_->Create(config, libwebrtc::RTCMediaConstraints::Create());
    ASSERT_TRUE(pc_.get() != nullptr);
  }

  void TearDown() override {
    if (pc_) {
      factory_->Delete(pc_);
      pc_ = nullptr;
    }
    if (factory_) {
      factory_->Terminate();
      factory_ = nullptr;
    }
    LibWebRTC::Terminate();
  }

  scoped_refptr<libwebrtc::RTCRtpSender> AddSender(RTCMediaType type) {
    scoped_refptr<libwebrtc::RTCRtpTransceiver> transceiver =
        pc_->AddTransceiver(type);
    return transceiver ? transceiver->sender() : nullptr;
  }

  scoped_refptr<libwebrtc::RTCPeerConnectionFactory> factory_;
  scoped_refptr<libwebrtc::RTCPeerConnection> pc_;
};

TEST(RtpFecProtection, CreateDefaultsToAdaptive) {
  scoped_refptr<RTCRtpFecProtection> protection = RTCRtpFecProtection::Create();
  EXPECT_EQ(protection->mode(), RTCFecProtectionMode::kAdaptive);
  EXPECT_EQ(protection->protection_factor(), 0.0);
  EXPECT_FALSE(protection->has_key_frame_protection_factor());
  EXPECT_FALSE(protection->has_max_fec_frames());
  EXPECT_EQ(protection->max_fec_frames(), 0);
}

TEST(RtpFecProtection, OptionalFieldsCanBeCleared) {
  scoped_refptr<RTCRtpFecProtection> protection = RTCRtpFecProtection::Create();
  protection->set_protection_factor(0.25);
  // Unset, the key frame factor falls back to the protection factor.
  EXPECT_EQ(protection->key_frame_protection_factor(), 0.25);

  protection->set_key_frame_protection_factor(0.5);
  protection->set_max_fec_frames(3);
  EXPECT_TRUE(protection->has_key_frame_protection_factor());
  EXPECT_EQ(protection->key_frame_protection_factor(), 0.5);
  EXPECT_TRUE(protection->has_max_fec_frames());
  EXPECT_EQ(protection->max_fec_frames(), 3);

  protection->clear_key_frame_protection_factor();
  protection->clear_max_fec_frames();
  EXPECT_FALSE(protection->has_key_frame_protection_factor());
  EXPECT_FALSE(protection->has_max_fec_frames());
}

TEST_F(FecProtectionTest, UnsetByDefault) {
  scoped_refptr<libwebrtc::RTCRtpSender> sender =
      AddSender(RTCMediaType::VIDEO);
  ASSERT_TRUE(sender.get() != nullptr);
  EXPECT_TRUE(sender->parameters()->fec_protection().get() == nullptr);
}

TEST_F(FecProtectionTest, RoundTripsThroughVideoSender) {
  scoped_refptr<libwebrtc::RTCRtpSender> sender =
      AddSender(RTCMediaType::VIDEO);
  ASSERT_TRUE(sender.get() != nullptr);

  scoped_refptr<RTCRtpFecProtection> protection = RTCRtpFecProtection::Create();
  protection->set_mode(RTCFecProtectionMode::kMinimum);
  protection->set_protection_factor(0.2);
  protection->set_key_frame_protection_factor(0.4);
  protection->set_max_fec_frames(2);

  scoped_refptr<libwebrtc::RTCRtpParameters> parameters = sender->parameters();
  parameters->set_fec_protection(protection);
  ASSERT_TRUE(sender->set_parameters(parameters));

  scoped_refptr<RTCRtpFecProtection> applied =
      sender->parameters()->fec_protection();
  ASSERT_TRUE(applied.get() != nullptr);
  EXPECT_EQ(applied->mode(), RTCFecProtectionMode::kMinimum);
  EXPECT_EQ(applied->protection_factor(), 0.2);
  EXPECT_TRUE(applied->has_key_frame_protection_factor());
  EXPECT_EQ(applied->key_frame_protection_factor(), 0.4);
  EXPECT_EQ(applied->max_fec_frames(), 2);

  // Changing other parameters keeps the protection.
  parameters = sender->parameters();
  parameters->SetDegradationPreference(
      libwebrtc::RTCDegradationPreference::MAINTAIN_RESOLUTION);
  ASSERT_TRUE(sender->set_parameters(parameters));
  ASSERT_TRUE(sender->parameters()->fec_protection().get() != nullptr);

  // nullptr restores the adaptive default.
  parameters = sender->parameters();
  parameters->set_fec_protection(nullptr);
  ASSERT_TRUE(sender->set_parameters(parameters));
  EXPECT_TRUE(sender->parameters()->fec_protection().get() == nullptr);
}

TEST_F(FecProtectionTest, RejectsOutOfRangeValues) {
  scoped_refptr<libwebrtc::RTCRtpSender> sender =
      AddSender(RTCMediaType::VIDEO);
  ASSERT_TRUE(sender.get() != nullptr);

  scoped_refptr<RTCRtpFecProtection> protection = RTCRtpFecProtection::Create();
  protection->set_mode(RTCFecProtectionMode::kFixed);
  protection->set_protection_factor(1.5);
  scoped_refptr<libwebrtc::RTCRtpParameters> parameters = sender->parameters();
  parameters->set_fec_protection(protection);
  EXPECT_FALSE(sender->set_parameters(parameters));

  protection->set_protection_factor(0.5);
  protection->set_max_fec_frames(7);
  parameters = sender->parameters();
  parameters->set_fec_protection(protection);
  EXPECT_FALSE(sender->set_parameters(parameters));
}

TEST_F(FecProtectionTest, RejectedForAudioSender) {
  scoped_refptr<libwebrtc::RTCRtpSender> sender =
      AddSender(RTCMediaType::AUDIO);
  ASSERT_TRUE(sender.get() != nullptr);

  scoped_refptr<libwebrtc::RTCRtpParameters> parameters = sender->parameters();
  parameters->set_fec_protection(RTCRtpFecProtection::Create());
  EXPECT_FALSE(sender->set_parameters(parameters));
}

}  // namespace
