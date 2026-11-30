cmake_minimum_required(VERSION 3.20)
project(rockchip_image_processor LANGUAGES CXX)

set(ROCKCHIP_SDK_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/../rv1126b_camera/three_cam_demo/media/out"
    CACHE PATH "Rockchip media SDK root containing include and lib")

add_subdirectory(src/fec)
add_subdirectory(src/rga)
add_subdirectory(src/image_processor)
