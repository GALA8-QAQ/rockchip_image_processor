find_path(ROCKCHIP_FEC_INCLUDE_DIR
    NAMES rk_ispfec_api.h
    PATHS "${ROCKCHIP_SDK_ROOT}/include/IspFec"
    NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH
    REQUIRED)
find_library(ROCKCHIP_FEC_LIBRARY
    NAMES IspFec
    PATHS "${ROCKCHIP_SDK_ROOT}/lib"
    NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH
    REQUIRED)

find_package(Threads REQUIRED)

add_library(rockchip_fec STATIC fec.cpp)
target_compile_features(rockchip_fec PUBLIC cxx_std_14)
set_target_properties(rockchip_fec PROPERTIES
    CXX_STANDARD 14
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO)

target_include_directories(rockchip_fec PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(rockchip_fec SYSTEM PUBLIC "${ROCKCHIP_FEC_INCLUDE_DIR}")
target_include_directories(rockchip_fec SYSTEM PRIVATE
    "${PROJECT_SOURCE_DIR}/third_party/rockchip_fec/include")
target_link_libraries(rockchip_fec PUBLIC "${ROCKCHIP_FEC_LIBRARY}")
target_link_libraries(rockchip_fec PRIVATE Threads::Threads)
