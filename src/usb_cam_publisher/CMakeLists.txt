add_library(usb_cam_component SHARED)

target_sources(usb_cam_component
  PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/usb_cam_node.cpp
)

target_include_directories(usb_cam_component
  PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)

target_link_libraries(usb_cam_component usb_cam_capture)

ament_target_dependencies(usb_cam_component
  rclcpp
  rclcpp_components
  sensor_msgs
)

rclcpp_components_register_node(
  usb_cam_component
  PLUGIN "usb_cam_publisher::UsbCamNode"
  EXECUTABLE usb_cam_node
)

install(TARGETS usb_cam_component
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
)
