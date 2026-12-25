#include "rtc_data_channel_impl.h"

namespace libwebrtc {
namespace {

RTCDataChannelState MapState(webrtc::DataChannelInterface::DataState state) {
  switch (state) {
    case webrtc::DataChannelInterface::kConnecting:
      return RTCDataChannelConnecting;
    case webrtc::DataChannelInterface::kOpen:
      return RTCDataChannelOpen;
    case webrtc::DataChannelInterface::kClosing:
      return RTCDataChannelClosing;
    case webrtc::DataChannelInterface::kClosed:
      return RTCDataChannelClosed;
  }
  return RTCDataChannelConnecting;
}

}  // namespace

RTCDataChannelImpl::RTCDataChannelImpl(
    webrtc::scoped_refptr<webrtc::DataChannelInterface> rtc_data_channel)
    : rtc_data_channel_(rtc_data_channel), crit_sect_(new webrtc::Mutex()) {
  rtc_data_channel_->RegisterObserver(this);
  // RegisterObserver() does not replay a state change that already happened.
  // A channel created while the SCTP transport is already ready can be opened
  // by OnTransportReady() before this observer is installed. Sync the current
  // state, but do not overwrite a newer value stored by OnStateChange().
  RTCDataChannelState expected = RTCDataChannelConnecting;
  state_.compare_exchange_strong(expected,
                                 MapState(rtc_data_channel_->state()));
  label_ = rtc_data_channel_->label();
}

RTCDataChannelImpl::~RTCDataChannelImpl() {
  rtc_data_channel_->UnregisterObserver();
}

void RTCDataChannelImpl::Send(const uint8_t* data, uint32_t size,
                              bool binary /*= false*/) {
  webrtc::CopyOnWriteBuffer copyOnWriteBuffer(data, size);
  webrtc::DataBuffer buffer(copyOnWriteBuffer, binary);
  rtc_data_channel_->Send(buffer);
}

void RTCDataChannelImpl::Close() {
  rtc_data_channel_->UnregisterObserver();
  rtc_data_channel_->Close();
}

void RTCDataChannelImpl::RegisterObserver(RTCDataChannelObserver* observer) {
  webrtc::MutexLock(crit_sect_.get());
  observer_ = observer;
}

void RTCDataChannelImpl::UnregisterObserver() {
  webrtc::MutexLock(crit_sect_.get());
  observer_ = nullptr;
}

const string RTCDataChannelImpl::label() const { return label_; }

int RTCDataChannelImpl::id() const { return rtc_data_channel_->id(); }

uint64_t RTCDataChannelImpl::buffered_amount() const { return rtc_data_channel_->buffered_amount(); }

void RTCDataChannelImpl::OnStateChange() {
  RTCDataChannelState mapped = MapState(rtc_data_channel_->state());
  state_.store(mapped);
  webrtc::MutexLock(crit_sect_.get());
  if (observer_) observer_->OnStateChange(mapped);
}

RTCDataChannelState RTCDataChannelImpl::state() { return state_.load(); }

void RTCDataChannelImpl::OnMessage(const webrtc::DataBuffer& buffer) {
  if (observer_)
    observer_->OnMessage(buffer.data.data<char>(), buffer.data.size(),
                         buffer.binary);
}

void RTCDataChannelImpl::OnBufferedAmountChange(uint64_t sent_data_size) {
  if (observer_) observer_->OnBufferedAmountChange(sent_data_size);
}

}  // namespace libwebrtc
