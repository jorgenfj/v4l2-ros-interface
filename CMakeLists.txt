cmake_minimum_required(VERSION 3.8)
project(usb_cam_publisher)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_components REQUIRED)
find_package(sensor_msgs REQUIRED)
find_library(TURBOJPEG_LIB turbojpeg REQUIRED)

# ── Pure C++ capture library (no ROS2 deps) ──────────────────────────────────
add_library(usb_cam_capture STATIC src/usb_cam_capture.cpp)
set_target_properties(usb_cam_capture PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(usb_cam_capture PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
target_link_libraries(usb_cam_capture PUBLIC ${TURBOJPEG_LIB})

# ── ROS2 component ────────────────────────────────────────────────────────────
add_library(usb_cam_component SHARED src/usb_cam_node.cpp)
target_include_directories(usb_cam_component PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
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
  EXECUTABLE usb_cam_node)

install(TARGETS usb_cam_capture usb_cam_component
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
)
install(DIRECTORY include/
  DESTINATION include
)
install(DIRECTORY launch
  DESTINATION share/${PROJECT_NAME}
)

ament_package()
