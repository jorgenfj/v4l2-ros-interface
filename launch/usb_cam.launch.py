from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import ComposableNodeContainer
from launch_ros.descriptions import ComposableNode


def generate_launch_description():
    return LaunchDescription([
        DeclareLaunchArgument("device",     default_value="2"),
        DeclareLaunchArgument("frame_id",   default_value="camera"),
        DeclareLaunchArgument("use_config", default_value="false",
                              description="true=use mode preset, false=query device for best format"),
        DeclareLaunchArgument("mode",       default_value="mjpeg",
                              description="mjpeg (1920x1080@30) | yuyv (640x480@30) — only when use_config:=true",
                              choices=["mjpeg", "yuyv"]),
        DeclareLaunchArgument("output_format", default_value="bgr8",
                              description="jpeg (MJPEG only) | rgb8 | bgr8 | gray8",
                              choices=["jpeg", "rgb8", "bgr8", "gray8"]),

        ComposableNodeContainer(
            name="camera_container",
            namespace="",
            package="rclcpp_components",
            executable="component_container",
            composable_node_descriptions=[
                ComposableNode(
                    package="usb_cam_publisher",
                    plugin="usb_cam_publisher::UsbCamNode",
                    name="usb_cam",
                    parameters=[{
                        "device":        LaunchConfiguration("device"),
                        "frame_id":      LaunchConfiguration("frame_id"),
                        "use_config":    LaunchConfiguration("use_config"),
                        "mode":          LaunchConfiguration("mode"),
                        "output_format": LaunchConfiguration("output_format"),
                    }],
                    remappings=[
                        ("image_raw",        "/camera/image_raw"),
                        ("image_compressed", "/camera/image_compressed"),
                    ],
                ),
            ],
            output="screen",
        ),
    ])
