#include "image_processor.hpp"

#include <cerrno>
#include <climits>
#include <cstdint>

#include <rk_mpi_mb.h>
#include <rk_mpi_sys.h>

#define IMAGE_PROCESSOR_NV12_SIZE_NUMERATOR 3
#define IMAGE_PROCESSOR_NV12_SIZE_DENOMINATOR 2

namespace image_processor {

ImageProcessor::~ImageProcessor() { deinit(); }

int ImageProcessor::init(const FecConfig& correction, const ImageLayout& output) {
    if (output_frame.stVFrame.pMbBlk) return -EALREADY;

    const int output_stride = output.stride ? output.stride : output.width;
    if (output.width <= 0 || output.height <= 0 || output_stride < output.width) return -EINVAL;
    const uint64_t output_bytes = uint64_t(output_stride) * output.height;
    if (output_bytes > INT_MAX) return -EOVERFLOW;

    int result = fec.init(correction);
    if (result != 0) return result;

    const ImageLayout& rectified = correction.output;
    const int rectified_stride = rectified.stride ? rectified.stride : rectified.width;
    const uint64_t rectified_bytes = uint64_t(rectified_stride) * rectified.height *
        IMAGE_PROCESSOR_NV12_SIZE_NUMERATOR / IMAGE_PROCESSOR_NV12_SIZE_DENOMINATOR;
    // Rockit SYS：申请 FEC 写入、RGA 读取的连续布局 NV12 缓冲。
    result = RK_MPI_SYS_MmzAlloc(&corrected_buffer, nullptr, nullptr,
                                static_cast<RK_U32>(rectified_bytes));
    if (result == 0) {
        // Rockit SYS：申请具有 CPU 缓存映射的灰度输出缓冲。
        result = RK_MPI_SYS_MmzAlloc_Cached(&output_frame.stVFrame.pMbBlk, nullptr, nullptr,
                                           static_cast<RK_U32>(output_bytes));
    }
    if (result == 0) {
        // Rockit MB：取得校正缓冲的 DMA-BUF fd，供两个硬件共用。
        corrected_fd = RK_MPI_MB_Handle2Fd(corrected_buffer);
        // Rockit MB：取得输出缓冲的 DMA-BUF fd，供 RGA 写入。
        const int output_fd = RK_MPI_MB_Handle2Fd(output_frame.stVFrame.pMbBlk);
        // Rockchip librga：将校正缓冲的 Y 平面描述为 Y400 图像。
        const rga_buffer_t source = wrapbuffer_fd(corrected_fd, rectified.width, rectified.height,
            RK_FORMAT_YCbCr_400, rectified_stride, rectified.height);
        // Rockchip librga：描述固定目标尺寸及灰度输出布局。
        const rga_buffer_t destination = wrapbuffer_fd(output_fd, output.width, output.height,
            RK_FORMAT_YCbCr_400, output_stride, output.height);
        if (rga.init(source, destination) != IM_STATUS_SUCCESS) result = -EIO;
    }
    if (result == 0) {
        auto& frame = output_frame.stVFrame;
        frame.u32Width = output.width;
        frame.u32Height = output.height;
        frame.u32VirWidth = output_stride;
        frame.u32VirHeight = output.height;
        frame.enField = VIDEO_FIELD_FRAME;
        frame.enPixelFormat = RK_FMT_YUV400SP;
        frame.enVideoFormat = VIDEO_FORMAT_LINEAR;
        frame.enCompressMode = COMPRESS_MODE_NONE;
        frame.enDynamicRange = DYNAMIC_RANGE_SDR8;
        // Rockit MB：取得输出的 CPU 映射地址，随帧描述一起借出。
        frame.pVirAddr[RK_COLOR_YUV_Y_PLANE] = RK_MPI_MB_Handle2VirAddr(frame.pMbBlk);
        if (!frame.pVirAddr[RK_COLOR_YUV_Y_PLANE]) result = -EIO;
    }
    if (result != 0) {
        deinit();
        return result;
    }
    input_layout = correction.input;
    if (!input_layout.stride) input_layout.stride = input_layout.width;
    return 0;
}

int ImageProcessor::process(const VIDEO_FRAME_INFO_S& input, const VIDEO_FRAME_INFO_S*& output) {
    output = nullptr;
    if (!output_frame.stVFrame.pMbBlk) return -ENODEV;

    const auto& frame = input.stVFrame;
    if (!frame.pMbBlk || frame.pMbBlk1 || frame.pMbBlk2 ||
        frame.pMbBlk == corrected_buffer || frame.pMbBlk == output_frame.stVFrame.pMbBlk ||
        frame.enPixelFormat != RK_FMT_YUV420SP || frame.enVideoFormat != VIDEO_FORMAT_LINEAR ||
        frame.enCompressMode != COMPRESS_MODE_NONE || frame.enDynamicRange != DYNAMIC_RANGE_SDR8 ||
        frame.u32Width != static_cast<RK_U32>(input_layout.width) ||
        frame.u32Height != static_cast<RK_U32>(input_layout.height) ||
        frame.u32VirWidth != static_cast<RK_U32>(input_layout.stride) ||
        frame.u32VirHeight != frame.u32Height) return -EINVAL;

    // Rockit MB：查询输入缓冲偏移，当前 FEC 从 DMA-BUF 起始位置读取。
    if (RK_MPI_MB_GetOffset(frame.pMbBlk) != 0) return -EINVAL;
    const uint64_t input_bytes = uint64_t(input_layout.stride) * input_layout.height *
        IMAGE_PROCESSOR_NV12_SIZE_NUMERATOR / IMAGE_PROCESSOR_NV12_SIZE_DENOMINATOR;
    // Rockit MB：确认输入容量覆盖完整的 NV12 平面布局。
    if (RK_MPI_MB_GetSize(frame.pMbBlk) < input_bytes) return -EINVAL;
    // Rockit MB：取得本帧输入 fd，供 FEC 同步读取。
    const int input_fd = RK_MPI_MB_Handle2Fd(frame.pMbBlk);
    int result = fec.process(input_fd, corrected_fd);
    if (result != 0) return result;
    if (rga.process() != IM_STATUS_SUCCESS) return -EIO;
    // Rockit SYS：在 CPU 读取前同步 RGA 写入的输出缓存。
    result = RK_MPI_SYS_MmzFlushCache(output_frame.stVFrame.pMbBlk, RK_TRUE);
    if (result != 0) return result;

    output_frame.stVFrame.u64PTS = frame.u64PTS;
    output_frame.stVFrame.u32TimeRef = frame.u32TimeRef;
    output_frame.stVFrame.enColorGamut = frame.enColorGamut;
    output_frame.stVFrame.enQuantRange = frame.enQuantRange;
    output = &output_frame;
    return 0;
}

void ImageProcessor::deinit() {
    rga.deinit();
    fec.deinit();
    // Rockit SYS：在硬件引用释放后回收灰度输出缓冲。
    if (output_frame.stVFrame.pMbBlk) RK_MPI_SYS_MmzFree(output_frame.stVFrame.pMbBlk);
    // Rockit SYS：回收两个硬件共用的校正缓冲。
    if (corrected_buffer) RK_MPI_SYS_MmzFree(corrected_buffer);
    output_frame = {};
    corrected_buffer = MB_INVALID_HANDLE;
    corrected_fd = -1;
    input_layout = {};
}

} // namespace image_processor
