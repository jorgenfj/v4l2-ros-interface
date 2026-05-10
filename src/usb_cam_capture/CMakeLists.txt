find_library(TURBOJPEG_LIB turbojpeg REQUIRED)

add_library(usb_cam_capture STATIC)

target_sources(usb_cam_capture
  PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/usb_cam_capture.cpp
)

set_target_properties(usb_cam_capture PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(usb_cam_capture
  PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../../include>
  $<INSTALL_INTERFACE:include>
)

target_link_libraries(usb_cam_capture PUBLIC ${TURBOJPEG_LIB})

install(TARGETS usb_cam_capture
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
)
