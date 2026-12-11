#include "rtc_desktop_device_impl.h"

#include "rtc_base/thread.h"
#include "rtc_desktop_capturer.h"
#include "rtc_desktop_media_list.h"
#include "rtc_video_device_impl.h"

namespace libwebrtc {

RTCDesktopDeviceImpl::RTCDesktopDeviceImpl(webrtc::Thread* signaling_thread)
    : signaling_thread_(signaling_thread) {}

RTCDesktopDeviceImpl::~RTCDesktopDeviceImpl() {}

scoped_refptr<RTCDesktopCapturer> RTCDesktopDeviceImpl::CreateDesktopCapturer(
    scoped_refptr<MediaSource> source, bool showCursor) {
  MediaSourceImpl* source_impl = static_cast<MediaSourceImpl*>(source.get());
  return new RefCountedObject<RTCDesktopCapturerImpl>(
      source_impl->type(), source_impl->source_id(), signaling_thread_, source,
      showCursor);
}

scoped_refptr<RTCDesktopCapturer>
RTCDesktopDeviceImpl::CreateDesktopCapturerWithOptions(
    scoped_refptr<MediaSource> source,
    const RTCDesktopCapturerOptions& options) {
  MediaSourceImpl* source_impl = static_cast<MediaSourceImpl*>(source.get());
  return new RefCountedObject<RTCDesktopCapturerImpl>(
      source_impl->type(), source_impl->source_id(), signaling_thread_, source,
      options);
}

bool RTCDesktopDeviceImpl::SystemPicksSource() {
#if defined(WEBRTC_USE_PIPEWIRE)
  return webrtc::DesktopCapturer::IsRunningUnderWayland();
#else
  return false;
#endif
}

scoped_refptr<RTCDesktopCapturer>
RTCDesktopDeviceImpl::CreatePickedDesktopCapturer(
    const RTCDesktopCapturerOptions& options) {
  if (!SystemPicksSource()) {
    return nullptr;
  }
  // Without a source ID, the capturer selects nothing, and the system's
  // picker chooses when it starts.
  return new RefCountedObject<RTCDesktopCapturerImpl>(
      kScreen, -1, signaling_thread_, nullptr, options);
}

scoped_refptr<RTCDesktopMediaList> RTCDesktopDeviceImpl::GetDesktopMediaList(
    DesktopType type) {
  if (desktop_media_lists_.find(type) == desktop_media_lists_.end()) {
    desktop_media_lists_[type] =
        new RefCountedObject<RTCDesktopMediaListImpl>(type, signaling_thread_);
  }
  return desktop_media_lists_[type];
}

}  // namespace libwebrtc
