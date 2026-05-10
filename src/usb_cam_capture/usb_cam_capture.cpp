#include "usb_cam_capture/usb_cam_capture.hpp"

#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <stdexcept>

namespace usb_cam {

OutputFormat parse_output_format(const std::string & s)
{
    if (s == "jpeg")  return OutputFormat::JPEG;
    if (s == "rgb8")  return OutputFormat::RGB8;
    if (s == "bgr8")  return OutputFormat::BGR8;
    if (s == "gray8") return OutputFormat::GRAY8;
    throw std::invalid_argument("Unknown output format: '" + s + "'. Use jpeg|rgb8|bgr8|gray8");
}

static const char * encoding_string(OutputFormat fmt)
{
    switch (fmt) {
        case OutputFormat::JPEG:  return "jpeg";
        case OutputFormat::RGB8:  return "rgb8";
        case OutputFormat::BGR8:  return "bgr8";
        case OutputFormat::GRAY8: return "mono8";
    }
    return "";
}

DeviceFormat query_best_format(int device_idx)
{
    const std::string path = "/dev/video" + std::to_string(device_idx);
    const int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK);
    if (fd < 0) {
        throw std::runtime_error("Cannot open " + path + " for format enumeration");
    }

    DeviceFormat best{};
    int64_t best_score = -1;

    v4l2_fmtdesc fmtdesc{};
    fmtdesc.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    while (::ioctl(fd, VIDIOC_ENUM_FMT, &fmtdesc) == 0) {
        const bool is_mjpeg = (fmtdesc.pixelformat == V4L2_PIX_FMT_MJPEG);

        char fourcc_str[5] = {};
        fourcc_str[0] = static_cast<char>((fmtdesc.pixelformat >>  0) & 0xFF);
        fourcc_str[1] = static_cast<char>((fmtdesc.pixelformat >>  8) & 0xFF);
        fourcc_str[2] = static_cast<char>((fmtdesc.pixelformat >> 16) & 0xFF);
        fourcc_str[3] = static_cast<char>((fmtdesc.pixelformat >> 24) & 0xFF);

        v4l2_frmsizeenum frmsize{};
        frmsize.pixel_format = fmtdesc.pixelformat;

        while (::ioctl(fd, VIDIOC_ENUM_FRAMESIZES, &frmsize) == 0) {
            int w, h;
            if (frmsize.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
                w = static_cast<int>(frmsize.discrete.width);
                h = static_cast<int>(frmsize.discrete.height);
            } else {
                w = static_cast<int>(frmsize.stepwise.max_width);
                h = static_cast<int>(frmsize.stepwise.max_height);
            }

            v4l2_frmivalenum frmival{};
            frmival.pixel_format = fmtdesc.pixelformat;
            frmival.width        = static_cast<uint32_t>(w);
            frmival.height       = static_cast<uint32_t>(h);

            int max_fps = 1;
            while (::ioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &frmival) == 0) {
                int fps = 0;
                if (frmival.type == V4L2_FRMIVAL_TYPE_DISCRETE) {
                    if (frmival.discrete.numerator > 0) {
                        fps = static_cast<int>(
                            frmival.discrete.denominator / frmival.discrete.numerator);
                    }
                } else if (frmival.stepwise.min.numerator > 0) {
                    fps = static_cast<int>(
                        frmival.stepwise.min.denominator / frmival.stepwise.min.numerator);
                }
                max_fps = std::max(max_fps, fps);
                ++frmival.index;
            }

            const int64_t score =
                (is_mjpeg ? INT64_C(2'000'000'000) : INT64_C(0)) +
                static_cast<int64_t>(w) * h * 1000 +
                max_fps;

            if (score > best_score) {
                best_score = score;
                best       = {std::string(fourcc_str), w, h, max_fps};
            }

            ++frmsize.index;
        }
        ++fmtdesc.index;
    }

    ::close(fd);

    if (best_score < 0) {
        throw std::runtime_error("No V4L2 formats found on " + path);
    }
    return best;
}

UsbCamCapture::UsbCamCapture(
    int device_idx,
    const std::string & capture_fourcc,
    int width, int height, int fps,
    OutputFormat output_format)
: output_format_(output_format)
{
    tj_handle_ = tjInitDecompress();
    if (!tj_handle_) {
        throw std::runtime_error("tjInitDecompress failed");
    }
    const std::string path = "/dev/video" + std::to_string(device_idx);

    pixelformat_ = v4l2_fourcc(
        capture_fourcc[0], capture_fourcc[1], capture_fourcc[2], capture_fourcc[3]);

    // YUYV→JPEG is not supported (would require encode, which is out of scope)
    if (pixelformat_ != V4L2_PIX_FMT_MJPEG && output_format_ == OutputFormat::JPEG) {
        throw std::invalid_argument(
            "Output format 'jpeg' requires MJPEG capture mode (capture fourcc is '" +
            capture_fourcc + "')");
    }

    fd_ = ::open(path.c_str(), O_RDWR | O_NONBLOCK);
    if (fd_ < 0) {
        throw std::runtime_error("Cannot open " + path);
    }

    width_  = width;
    height_ = height;

    v4l2_format fmt{};
    fmt.type                = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width       = static_cast<uint32_t>(width);
    fmt.fmt.pix.height      = static_cast<uint32_t>(height);
    fmt.fmt.pix.pixelformat = pixelformat_;
    fmt.fmt.pix.field       = V4L2_FIELD_ANY;
    if (::ioctl(fd_, VIDIOC_S_FMT, &fmt) < 0) {
        throw std::runtime_error("VIDIOC_S_FMT failed");
    }

    v4l2_streamparm parm{};
    parm.type                                  = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    parm.parm.capture.timeperframe.numerator   = 1;
    parm.parm.capture.timeperframe.denominator = static_cast<uint32_t>(fps);
    ::ioctl(fd_, VIDIOC_S_PARM, &parm);  // best-effort

    v4l2_requestbuffers req{};
    req.count  = 4;
    req.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (::ioctl(fd_, VIDIOC_REQBUFS, &req) < 0) {
        throw std::runtime_error("VIDIOC_REQBUFS failed");
    }
    if (req.count < 2) {
        throw std::runtime_error("Insufficient buffer memory on " + path);
    }

    buffers_.resize(req.count);
    for (uint32_t i = 0; i < req.count; ++i) {
        v4l2_buffer buf{};
        buf.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index  = i;
        if (::ioctl(fd_, VIDIOC_QUERYBUF, &buf) < 0) {
            throw std::runtime_error("VIDIOC_QUERYBUF failed");
        }
        buffers_[i].length = buf.length;
        buffers_[i].start  = ::mmap(
            nullptr, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED,
            fd_, buf.m.offset);
        if (buffers_[i].start == MAP_FAILED) {
            throw std::runtime_error("mmap failed for buffer " + std::to_string(i));
        }
    }

    for (uint32_t i = 0; i < buffers_.size(); ++i) {
        v4l2_buffer buf{};
        buf.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index  = i;
        if (::ioctl(fd_, VIDIOC_QBUF, &buf) < 0) {
            throw std::runtime_error("VIDIOC_QBUF failed");
        }
    }

    v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (::ioctl(fd_, VIDIOC_STREAMON, &type) < 0) {
        throw std::runtime_error("VIDIOC_STREAMON failed");
    }

    // Pre-allocate buffers
    if (pixelformat_ != V4L2_PIX_FMT_MJPEG) {
        raw_buf_.resize(static_cast<size_t>(width_ * height_ * 2));  // YUYV: 2 bytes/pixel
    }
    switch (output_format_) {
        case OutputFormat::JPEG:
            break;
        case OutputFormat::RGB8:
        case OutputFormat::BGR8:
            output_buf_.resize(static_cast<size_t>(width_ * height_ * 3));
            break;
        case OutputFormat::GRAY8:
            output_buf_.resize(static_cast<size_t>(width_ * height_));
            break;
    }

    // Compute steady_clock → system_clock offset (sampled back-to-back)
    using namespace std::chrono;
    const auto t_steady = steady_clock::now();
    const auto t_system = system_clock::now();
    clock_offset_ns_ =
        duration_cast<nanoseconds>(t_system.time_since_epoch()).count() -
        duration_cast<nanoseconds>(t_steady.time_since_epoch()).count();
}

UsbCamCapture::~UsbCamCapture()
{
    stop();

    if (tj_handle_) {
        tjDestroy(tj_handle_);
    }

    if (fd_ >= 0) {
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        ::ioctl(fd_, VIDIOC_STREAMOFF, &type);
        for (auto & buf : buffers_) {
            if (buf.start && buf.start != MAP_FAILED) {
                ::munmap(buf.start, buf.length);
            }
        }
        ::close(fd_);
    }
}

void UsbCamCapture::start(FrameCallback callback)
{
    callback_       = std::move(callback);
    running_        = true;
    capture_thread_ = std::thread(&UsbCamCapture::capture_loop, this);
}

void UsbCamCapture::stop()
{
    running_ = false;
    if (capture_thread_.joinable()) {
        capture_thread_.join();
    }
}

void UsbCamCapture::capture_loop()
{
    const std::string encoding = encoding_string(output_format_);

    while (running_) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd_, &fds);
        timeval tv{0, 500'000};  // 500 ms — keeps shutdown responsive

        const int r = ::select(fd_ + 1, &fds, nullptr, nullptr, &tv);
        if (r == 0) continue;
        if (r < 0) break;

        v4l2_buffer buf{};
        buf.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (::ioctl(fd_, VIDIOC_DQBUF, &buf) < 0) continue;

        const auto * raw = static_cast<const uint8_t *>(buffers_[buf.index].start);

        const int64_t v4l2_ns =
            static_cast<int64_t>(buf.timestamp.tv_sec)  * 1'000'000'000LL +
            static_cast<int64_t>(buf.timestamp.tv_usec) * 1'000LL;
        const bool is_monotonic =
            (buf.flags & V4L2_BUF_FLAG_TIMESTAMP_MASK) == V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC;
        const int64_t stamp_ns = v4l2_ns + (is_monotonic ? clock_offset_ns_ : 0LL);

        // Copy raw bytes out of the mmap buffer, then requeue immediately so
        // the kernel can fill it again while we decode below.
        raw_buf_.assign(raw, raw + buf.bytesused);
        ::ioctl(fd_, VIDIOC_QBUF, &buf);

        const uint8_t * out_data = nullptr;
        size_t          out_size = 0;

        if (pixelformat_ == V4L2_PIX_FMT_MJPEG) {
            switch (output_format_) {
                case OutputFormat::JPEG:
                    out_data = raw_buf_.data();
                    out_size = raw_buf_.size();
                    break;
                case OutputFormat::RGB8:
                    tjDecompress2(tj_handle_,
                        raw_buf_.data(), static_cast<unsigned long>(raw_buf_.size()),
                        output_buf_.data(), width_, 0, height_, TJPF_RGB, TJFLAG_FASTDCT);
                    out_data = output_buf_.data();
                    out_size = output_buf_.size();
                    break;
                case OutputFormat::BGR8:
                    tjDecompress2(tj_handle_,
                        raw_buf_.data(), static_cast<unsigned long>(raw_buf_.size()),
                        output_buf_.data(), width_, 0, height_, TJPF_BGR, TJFLAG_FASTDCT);
                    out_data = output_buf_.data();
                    out_size = output_buf_.size();
                    break;
                case OutputFormat::GRAY8:
                    tjDecompress2(tj_handle_,
                        raw_buf_.data(), static_cast<unsigned long>(raw_buf_.size()),
                        output_buf_.data(), width_, 0, height_, TJPF_GRAY, TJFLAG_FASTDCT);
                    out_data = output_buf_.data();
                    out_size = output_buf_.size();
                    break;
            }
        } else {  // YUYV
            switch (output_format_) {
                case OutputFormat::RGB8:
                    yuyv_to_rgb8(raw_buf_.data(), output_buf_.data(), width_, height_);
                    break;
                case OutputFormat::BGR8:
                    yuyv_to_bgr8(raw_buf_.data(), output_buf_.data(), width_, height_);
                    break;
                case OutputFormat::GRAY8:
                    yuyv_to_gray8(raw_buf_.data(), output_buf_.data(), width_, height_);
                    break;
                case OutputFormat::JPEG:
                    break;  // guarded in constructor — unreachable
            }
            out_data = output_buf_.data();
            out_size = output_buf_.size();
        }

        callback_(Frame{out_data, out_size, width_, height_, encoding, stamp_ns});
    }
}

}  // namespace usb_cam
