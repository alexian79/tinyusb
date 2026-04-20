cmake_minimum_required(VERSION 3.20)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../../hw/bsp/family_support.cmake)

project(double_buffer_hs C CXX ASM)

# Checks this example is valid for the family and initializes the project
family_initialize_project(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR})

# Espressif has its own cmake build system
if(FAMILY STREQUAL "espressif")
  return()
endif()

add_executable(${PROJECT_NAME})

# Example source files
target_sources(${PROJECT_NAME} PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src/main.c
  ${CMAKE_CURRENT_SOURCE_DIR}/src/usb_descriptors.c
  ${CMAKE_CURRENT_SOURCE_DIR}/src/double_buffer.c
  )

# Example include directories
target_include_directories(${PROJECT_NAME} PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  )

# Add FreeRTOS include path explicitly for user code that uses FreeRTOS APIs directly
if(TARGET freertos_kernel)
  get_target_property(FREERTOS_INCLUDES freertos_kernel INCLUDE_DIRECTORIES)
  target_include_directories(${PROJECT_NAME} PUBLIC ${FREERTOS_INCLUDES})
endif()

# Configure compilation flags and libraries for the example with FreeRTOS.
family_configure_device_example(${PROJECT_NAME} freertos)
