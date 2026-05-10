#pragma once

#include "usb_cam_capture/conversions.hpp"

#include <turbojpeg.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace usb_cam {

struct Preset {
    std::string fourcc;
    int width, height, fps;
};

inline const std::map<std::string, Preset> PRESETS = {
    {"mjpeg", {"MJPG", 1920, 1080, 30}},
    {"yuyv",  {"YUYV",  640,  480, 30}},
};

struct DeviceFormat {
    std::string fourcc;
    int width{}, height{}, fps{};
};

DeviceFormat query_best_format(int device_idx);

// ── Output encoding ───────────────────────────────────────────────────────────
//
// Not all combinations of capture format × output encoding are valid:
//   MJPEG → jpeg | rgb8 | bgr8 | gray8   (all supported)
//   YUYV  → rgb8 | bgr8 | gray8          (jpeg output is not supported from YUYV)

enum class OutputFormat { JPEG, RGB8, BGR8, GRAY8 };

// Accepts "jpeg", "rgb8", "bgr8", "gray8". Throws std::invalid_argument on unknown value.
OutputFormat parse_output_format(const std::string & s);

// ── Frame delivered to the callback ──────────────────────────────────────────
//
// data is valid only for the duration of the callback.
//   "jpeg"  → raw JPEG bytes (MJPEG capture, pass-through)
//   "rgb8"  → packed RGB,  width * height * 3 bytes
//   "bgr8"  → packed BGR,  width * height * 3 bytes
//   "mono8" → grayscale,   width * height * 1 byte  (gray8 output)

struct Frame {
    const uint8_t * data;
    size_t          size;
    int             width;
    int             height;
    std::string     encoding;  // "jpeg" | "rgb8" | "bgr8" | "mono8"
    int64_t         stamp_ns;  // nanoseconds since UNIX epoch (system_clock equivalent)
};

using FrameCallback = std::function<void(const Frame &)>;

struct MmapBuffer {
    void * start{nullptr};
    size_t length{0};
};

class UsbCamCapture
{
public:
    UsbCamCapture(
        int device_idx,
        const std::string & capture_fourcc,
        int width, int height, int fps,
        OutputFormat output_format);

    ~UsbCamCapture();

    UsbCamCapture(const UsbCamCapture &)             = delete;
    UsbCamCapture & operator=(const UsbCamCapture &) = delete;

    void start(FrameCallback callback);
    void stop();

private:
    void capture_loop();

    int          fd_{-1};
    int          width_{}, height_{};
    uint32_t     pixelformat_{};
    OutputFormat output_format_;

    tjhandle     tj_handle_{nullptr};     // reusable turbojpeg decompressor

    std::vector<MmapBuffer> buffers_;
    std::vector<uint8_t>    raw_buf_;     // copy of mmap bytes, taken before QBUF
    std::vector<uint8_t>    output_buf_;  // decoded / converted output

    int64_t clock_offset_ns_{0};

    FrameCallback     callback_;
    std::atomic<bool> running_{false};
    std::thread       capture_thread_;
};

}  // namespace usb_cam
