#include "usb_cam_publisher/usb_cam_node.hpp"

namespace usb_cam_publisher {

UsbCamNode::UsbCamNode(const rclcpp::NodeOptions & options)
: Node("usb_cam", options)
{
    declare_parameter("device",        rclcpp::ParameterType::PARAMETER_INTEGER);
    declare_parameter("frame_id",      rclcpp::ParameterType::PARAMETER_STRING);
    declare_parameter("use_config",    rclcpp::ParameterType::PARAMETER_BOOL);
    declare_parameter("mode",          rclcpp::ParameterType::PARAMETER_STRING);
    declare_parameter("output_format", rclcpp::ParameterType::PARAMETER_STRING);

    const int  device_idx     = static_cast<int>(get_parameter("device").as_int());
    frame_id_                 = get_parameter("frame_id").as_string();
    const bool use_config     = get_parameter("use_config").as_bool();
    const auto output_fmt_str = get_parameter("output_format").as_string();

    std::string fourcc;
    int width{}, height{}, fps{};

    if (use_config) {
        const auto mode     = get_parameter("mode").as_string();
        const auto & preset = usb_cam::PRESETS.at(mode);
        fourcc = preset.fourcc;
        width  = preset.width;
        height = preset.height;
        fps    = preset.fps;
        RCLCPP_INFO(get_logger(), "Config preset [%s]: %dx%d@%dfps on /dev/video%d",
                    mode.c_str(), width, height, fps, device_idx);
    } else {
        const auto fmt = usb_cam::query_best_format(device_idx);
        fourcc = fmt.fourcc;
        width  = fmt.width;
        height = fmt.height;
        fps    = fmt.fps;
        RCLCPP_INFO(get_logger(), "Queried best format [%s]: %dx%d@%dfps on /dev/video%d",
                    fourcc.c_str(), width, height, fps, device_idx);
    }

    const auto output_format = usb_cam::parse_output_format(output_fmt_str);

    capture_ = std::make_unique<usb_cam::UsbCamCapture>(
        device_idx, fourcc, width, height, fps, output_format);

    if (output_format == usb_cam::OutputFormat::JPEG) {
        compressed_pub_ = create_publisher<sensor_msgs::msg::CompressedImage>(
            "image_compressed", rclcpp::QoS(10));
    } else {
        image_pub_ = create_publisher<sensor_msgs::msg::Image>(
            "image_raw", rclcpp::SensorDataQoS());
    }

    RCLCPP_INFO(get_logger(), "Output encoding: %s", output_fmt_str.c_str());
    capture_->start([this](const usb_cam::Frame & frame) { on_frame(frame); });
}

UsbCamNode::~UsbCamNode()
{
    if (capture_) {
        capture_->stop();
    }
}

void UsbCamNode::on_frame(const usb_cam::Frame & frame)
{
    const rclcpp::Time stamp(frame.stamp_ns, RCL_ROS_TIME);

    if (frame.encoding == "jpeg") {
        auto msg             = std::make_unique<sensor_msgs::msg::CompressedImage>();
        msg->header.stamp    = stamp;
        msg->header.frame_id = frame_id_;
        msg->format          = "jpeg";
        msg->data.assign(frame.data, frame.data + frame.size);
        compressed_pub_->publish(std::move(msg));
    } else {
        const uint32_t channels =
            (frame.encoding == "mono8") ? 1u : 3u;

        auto msg             = std::make_unique<sensor_msgs::msg::Image>();
        msg->header.stamp    = stamp;
        msg->header.frame_id = frame_id_;
        msg->width           = static_cast<uint32_t>(frame.width);
        msg->height          = static_cast<uint32_t>(frame.height);
        msg->encoding        = frame.encoding;
        msg->step            = static_cast<uint32_t>(frame.width) * channels;
        msg->data.assign(frame.data, frame.data + frame.size);
        image_pub_->publish(std::move(msg));
    }
}

}  // namespace usb_cam_publisher

#include "rclcpp_components/register_node_macro.hpp"
RCLCPP_COMPONENTS_REGISTER_NODE(usb_cam_publisher::UsbCamNode)
