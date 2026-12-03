cmake_minimum_required(VERSION 3.28)
project(jsonpp VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 安装目录变量要在定义目标的包含路径之前就绪。
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# 源码含中文注释（UTF-8 无 BOM），MSVC 必须显式声明编码。
if(MSVC)
  add_compile_options(/utf-8)
endif()

# json++ 本体是单头文件封装，但 yyjson 必须按 C 编译，
# 因此库里只有一个 C 源文件；头文件通过公开包含路径暴露。
add_library(jsonpp STATIC src/yyjson.c)
add_library(jsonpp::jsonpp ALIAS jsonpp)
target_include_directories(jsonpp PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(jsonpp PROPERTIES
  C_STANDARD 99
  OUTPUT_NAME jsonpp)

if(MSVC)
  # 公开头文件含中文注释（UTF-8 无 BOM），下游也必须按 UTF-8 解析。
  target_compile_options(jsonpp INTERFACE /utf-8)
endif()

option(JSONPP_BUILD_DEMO "构建示例与自检程序" ON)
if(JSONPP_BUILD_DEMO)
  add_executable(jsonpp_demo main.cc)
  target_link_libraries(jsonpp_demo PRIVATE jsonpp)
  enable_testing()
  add_test(NAME jsonpp_demo COMMAND jsonpp_demo)
endif()

# 安装与包配置：让下游可以直接 find_package(jsonpp)。
install(TARGETS jsonpp
  EXPORT jsonppTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES src/jsonpp.hh src/yyjson.h
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT jsonppTargets
  FILE jsonppTargets.cmake
  NAMESPACE jsonpp::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/jsonpp)

configure_package_config_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/cmake/jsonppConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/jsonppConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/jsonpp)
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/jsonppConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/jsonppConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/jsonppConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/jsonpp)
