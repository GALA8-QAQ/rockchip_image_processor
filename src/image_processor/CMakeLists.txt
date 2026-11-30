find_path(ROCKCHIP_MPI_INCLUDE_DIR
    NAMES rk_mpi_sys.h
    PATHS "${ROCKCHIP_SDK_ROOT}/include"
    NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH
    REQUIRED)
find_library(ROCKCHIP_ROCKIT_LIBRARY
    NAMES rockit
    PATHS "${ROCKCHIP_SDK_ROOT}/lib"
    NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH
    REQUIRED)

add_library(rockchip_image_processor STATIC image_processor.cpp)
target_compile_features(rockchip_image_processor PUBLIC cxx_std_14)
set_target_properties(rockchip_image_processor PROPERTIES
    CXX_STANDARD 14
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO)

target_include_directories(rockchip_image_processor PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(rockchip_image_processor SYSTEM PUBLIC "${ROCKCHIP_MPI_INCLUDE_DIR}")
target_link_libraries(rockchip_image_processor PUBLIC
    rockchip_fec rockchip_rga "${ROCKCHIP_ROCKIT_LIBRARY}")
