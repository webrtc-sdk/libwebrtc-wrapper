#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "test/gtest.h"

#include "libwebrtc.h"
#include "rtc_data_channel.h"
#include "rtc_mediaconstraints.h"
#include "rtc_peerconnection.h"
#include "rtc_peerconnection_factory.h"

namespace {

using libwebrtc::scoped_refptr;

constexpr int kTimeoutSeconds = 15;

struct SdpOutcome {
  bool ok = false;
  std::string sdp;
  std::string type;
  std::string error;
};

template <typename StartFn>
SdpOutcome AwaitSdpCreate(StartFn start) {
  auto promise = std::make_shared<std::promise<SdpOutcome>>();
  std::future<SdpOutcome> future = promise->get_future();
  start(
      [promise](libwebrtc::string sdp, libwebrtc::string type) {
        SdpOutcome outcome;
        outcome.ok = true;
        outcome.sdp = sdp.std_string();
        outcome.type = type.std_string();
        promise->set_value(std::move(outcome));
      },
      [promise](const char* error) {
        SdpOutcome outcome;
        outcome.error = error ? error : "unknown error";
        promise->set_value(std::move(outcome));
      });
  if (future.wait_for(std::chrono::seconds(kTimeoutSeconds)) !=
      std::future_status::ready) {
    return SdpOutcome{false, "", "", "timed out"};
  }
  return future.get();
}

template <typename StartFn>
bool AwaitSetSdp(StartFn start, std::string* error) {
  auto promise = std::make_shared<std::promise<std::string>>();
  std::future<std::string> future = promise->get_future();
  start([promise]() { promise->set_value(std::string()); },
        [promise](const char* message) {
          promise->set_value(message ? message : "unknown error");
        });
  if (future.wait_for(std::chrono::seconds(kTimeoutSeconds)) !=
      std::future_status::ready) {
    *error = "timed out";
    return false;
  }
  *error = future.get();
  return error->empty();
}

SdpOutcome AwaitLocalDescription(
    scoped_refptr<libwebrtc::RTCPeerConnection> pc) {
  auto promise = std::make_shared<std::promise<SdpOutcome>>();
  std::future<SdpOutcome> future = promise->get_future();
  pc->GetLocalDescription(
      [promise](const char* sdp, const char* type) {
        SdpOutcome outcome;
        outcome.ok = true;
        outcome.sdp = sdp ? sdp : "";
        outcome.type = type ? type : "";
        promise->set_value(std::move(outcome));
      },
      [promise](const char* error) {
        SdpOutcome outcome;
        outcome.error = error ? error : "unknown error";
        promise->set_value(std::move(outcome));
      });
  if (future.wait_for(std::chrono::seconds(kTimeoutSeconds)) !=
      std::future_status::ready) {
    return SdpOutcome{false, "", "", "timed out"};
  }
  return future.get();
}

template <typename Predicate>
bool WaitFor(Predicate predicate, int timeout_seconds = kTimeoutSeconds) {
  const auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::seconds(timeout_seconds);
  while (std::chrono::steady_clock::now() < deadline) {
    if (predicate()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  return predicate();
}

class LabelObserver : public libwebrtc::RTCPeerConnectionObserver {
 public:
  void OnSignalingState(libwebrtc::RTCSignalingState) override {}
  void OnPeerConnectionState(libwebrtc::RTCPeerConnectionState) override {}
  void OnIceGatheringState(libwebrtc::RTCIceGatheringState) override {}
  void OnIceConnectionState(libwebrtc::RTCIceConnectionState) override {}
  void OnIceCandidate(scoped_refptr<libwebrtc::RTCIceCandidate>) override {}
  void OnAddStream(scoped_refptr<libwebrtc::RTCMediaStream>) override {}
  void OnRemoveStream(scoped_refptr<libwebrtc::RTCMediaStream>) override {}
  void OnDataChannel(scoped_refptr<libwebrtc::RTCDataChannel> channel) override {
    std::lock_guard<std::mutex> lock(mutex_);
    labels_.push_back(channel->label().std_string());
  }
  void OnRenegotiationNeeded() override {}
  void OnTrack(scoped_refptr<libwebrtc::RTCRtpTransceiver>) override {}
  void OnAddTrack(libwebrtc::vector<scoped_refptr<libwebrtc::RTCMediaStream>>,
                  scoped_refptr<libwebrtc::RTCRtpReceiver>) override {}
  void OnRemoveTrack(scoped_refptr<libwebrtc::RTCRtpReceiver>) override {}

  bool Saw(const std::string& label) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& received : labels_) {
      if (received == label) return true;
    }
    return false;
  }

 private:
  std::mutex mutex_;
  std::vector<std::string> labels_;
};

class DataChannelAfterTransportReadyTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(libwebrtc::LibWebRTC::Initialize());
    factory_ = libwebrtc::LibWebRTC::CreateRTCPeerConnectionFactory();
    ASSERT_TRUE(factory_.get() != nullptr);
    ASSERT_TRUE(factory_->Initialize());

    pc1_ = CreatePeerConnection();
    pc2_ = CreatePeerConnection();
    ASSERT_TRUE(pc1_.get() != nullptr);
    ASSERT_TRUE(pc2_.get() != nullptr);

    observer2_ = std::make_unique<LabelObserver>();
    pc2_->RegisterRTCPeerConnectionObserver(observer2_.get());
  }

  void TearDown() override {
    second_ = nullptr;
    first_ = nullptr;
    if (pc2_.get() != nullptr) {
      pc2_->DeRegisterRTCPeerConnectionObserver();
    }
    if (pc1_.get() != nullptr) pc1_->Close();
    if (pc2_.get() != nullptr) pc2_->Close();
    pc1_ = nullptr;
    pc2_ = nullptr;
    observer2_.reset();
    if (factory_.get() != nullptr) {
      factory_->Terminate();
      factory_ = nullptr;
    }
    libwebrtc::LibWebRTC::Terminate();
  }

  scoped_refptr<libwebrtc::RTCPeerConnection> CreatePeerConnection() {
    libwebrtc::RTCConfiguration config{};
    return factory_->Create(config, libwebrtc::RTCMediaConstraints::Create());
  }

  scoped_refptr<libwebrtc::RTCPeerConnectionFactory> factory_;
  scoped_refptr<libwebrtc::RTCPeerConnection> pc1_;
  scoped_refptr<libwebrtc::RTCPeerConnection> pc2_;
  scoped_refptr<libwebrtc::RTCDataChannel> first_;
  scoped_refptr<libwebrtc::RTCDataChannel> second_;
  std::unique_ptr<LabelObserver> observer2_;
};

// A data channel created after the SCTP transport is ready is opened by an
// OnTransportReady() task posted before RTCDataChannelImpl can register its
// observer. RegisterObserver() does not replay the state change, so the
// wrapper must sync the current state itself.
TEST_F(DataChannelAfterTransportReadyTest, StateIsOpenForSecondChannel) {
  libwebrtc::RTCDataChannelInit init;
  first_ = pc1_->CreateDataChannel(libwebrtc::string("first"), &init);
  ASSERT_TRUE(first_.get() != nullptr);

  const SdpOutcome offer = AwaitSdpCreate(
      [this](libwebrtc::OnSdpCreateSuccess success,
             libwebrtc::OnSdpCreateFailure failure) {
        pc1_->CreateOffer(success, failure,
                          libwebrtc::RTCMediaConstraints::Create());
      });
  ASSERT_TRUE(offer.ok) << offer.error;
  std::string error;
  ASSERT_TRUE(AwaitSetSdp(
      [this, &offer](libwebrtc::OnSetSdpSuccess success,
                     libwebrtc::OnSetSdpFailure failure) {
        pc1_->SetLocalDescription(libwebrtc::string(offer.sdp),
                                  libwebrtc::string(offer.type), success,
                                  failure);
      },
      &error))
      << error;
  ASSERT_TRUE(WaitFor([this] {
    return pc1_->ice_gathering_state() ==
           libwebrtc::RTCIceGatheringStateComplete;
  })) << "pc1 ICE gathering timed out";
  const SdpOutcome offer_with_candidates = AwaitLocalDescription(pc1_);
  ASSERT_TRUE(offer_with_candidates.ok) << offer_with_candidates.error;

  ASSERT_TRUE(AwaitSetSdp(
      [this, &offer_with_candidates](libwebrtc::OnSetSdpSuccess success,
                                     libwebrtc::OnSetSdpFailure failure) {
        pc2_->SetRemoteDescription(
            libwebrtc::string(offer_with_candidates.sdp),
            libwebrtc::string(offer_with_candidates.type), success, failure);
      },
      &error))
      << error;

  const SdpOutcome answer = AwaitSdpCreate(
      [this](libwebrtc::OnSdpCreateSuccess success,
             libwebrtc::OnSdpCreateFailure failure) {
        pc2_->CreateAnswer(success, failure,
                           libwebrtc::RTCMediaConstraints::Create());
      });
  ASSERT_TRUE(answer.ok) << answer.error;
  ASSERT_TRUE(AwaitSetSdp(
      [this, &answer](libwebrtc::OnSetSdpSuccess success,
                      libwebrtc::OnSetSdpFailure failure) {
        pc2_->SetLocalDescription(libwebrtc::string(answer.sdp),
                                  libwebrtc::string(answer.type), success,
                                  failure);
      },
      &error))
      << error;
  ASSERT_TRUE(WaitFor([this] {
    return pc2_->ice_gathering_state() ==
           libwebrtc::RTCIceGatheringStateComplete;
  })) << "pc2 ICE gathering timed out";
  const SdpOutcome answer_with_candidates = AwaitLocalDescription(pc2_);
  ASSERT_TRUE(answer_with_candidates.ok) << answer_with_candidates.error;

  ASSERT_TRUE(AwaitSetSdp(
      [this, &answer_with_candidates](libwebrtc::OnSetSdpSuccess success,
                                      libwebrtc::OnSetSdpFailure failure) {
        pc1_->SetRemoteDescription(
            libwebrtc::string(answer_with_candidates.sdp),
            libwebrtc::string(answer_with_candidates.type), success, failure);
      },
      &error))
      << error;

  ASSERT_TRUE(WaitFor([this] {
    return pc1_->peer_connection_state() ==
               libwebrtc::RTCPeerConnectionStateConnected &&
           first_->state() == libwebrtc::RTCDataChannelOpen;
  })) << "connection did not become ready: pc1="
      << pc1_->peer_connection_state()
      << ", first=" << first_->state();

  // At this point the SCTP transport is already ready. Creating the second
  // channel takes the InternalCreateDataChannelWithProxy() path that posts
  // OnTransportReady() to the network thread before the wrapper registers its
  // observer.
  second_ = pc1_->CreateDataChannel(libwebrtc::string("second"), &init);
  ASSERT_TRUE(second_.get() != nullptr);

  EXPECT_TRUE(WaitFor([this] {
    return second_->state() == libwebrtc::RTCDataChannelOpen;
  })) << "second channel state remained " << second_->state();

  // The remote side receiving OnDataChannel proves the channel really opened
  // even when the local wrapper's cached state was stale.
  EXPECT_TRUE(WaitFor([this] { return observer2_->Saw("second"); }))
      << "remote peer never saw the second data channel";
  EXPECT_EQ(second_->state(), libwebrtc::RTCDataChannelOpen);
}

}  // namespace
