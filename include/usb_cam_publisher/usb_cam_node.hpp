#pragma once

#include <usb_cam_capture/usb_cam_capture.hpp>
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>
#include <sensor_msgs/msg/image.hpp>

#include <memory>
#include <string>

namespace usb_cam_publisher {

class UsbCamNode : public rclcpp::Node
{
public:
    explicit UsbCamNode(const rclcpp::NodeOptions & options);
    ~UsbCamNode();

private:
    void on_frame(const usb_cam::Frame & frame);

    std::unique_ptr<usb_cam::UsbCamCapture>                        capture_;

    rclcpp::Publisher<sensor_msgs::msg::CompressedImage>::SharedPtr compressed_pub_;
    rclcpp::Publisher<sensor_msgs::msg::Image>::SharedPtr           image_pub_;

    std::string frame_id_;
};

}  // namespace usb_cam_publisher
