find_path(ROCKCHIP_RGA_INCLUDE_DIR
    NAMES im2d.hpp
    PATHS "${ROCKCHIP_SDK_ROOT}/include/rga"
    NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH
    REQUIRED)
find_library(ROCKCHIP_RGA_LIBRARY
    NAMES rga
    PATHS "${ROCKCHIP_SDK_ROOT}/lib"
    NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH
    REQUIRED)

add_library(rockchip_rga STATIC rga.cpp)
target_compile_features(rockchip_rga PUBLIC cxx_std_14)
set_target_properties(rockchip_rga PROPERTIES
    CXX_STANDARD 14
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO)

target_include_directories(rockchip_rga PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(rockchip_rga SYSTEM PUBLIC "${ROCKCHIP_RGA_INCLUDE_DIR}")
target_link_libraries(rockchip_rga PUBLIC "${ROCKCHIP_RGA_LIBRARY}")
