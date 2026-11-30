#pragma once

#include <rk_comm_video.h>

#include "fec.hpp"
#include "rga.hpp"

namespace image_processor {

// 单路 NV12 校正和 Y 通道缩放；全部调用及输出借用由调用方串行安排。
class ImageProcessor {
public:
    ImageProcessor() = default;
    ~ImageProcessor();
    ImageProcessor(const ImageProcessor&) = delete;
    ImageProcessor& operator=(const ImageProcessor&) = delete;

    // 调用方先初始化 Rockit SYS，并保持到本对象释放资源后。
    // correction 指定输入、校正图布局及标定，output 指定最终灰度图布局。
    // stride 为字节数，0 表示 width；布局须满足 FEC 和 RGA 约束。
    // 成功返回 0；已初始化返回 -EALREADY；失败回收本次资源，可重试。
    // 错误返回负 errno 或 SDK 状态，RGA 失败返回 -EIO。
    int init(const FecConfig& correction, const ImageLayout& output);

    // 输入为 8 位线性、未压缩 NV12，尺寸和虚宽匹配初始化配置，虚高等于实高。
    // Y、UV 位于同一个零偏移 MB，容量覆盖完整两平面；输入存储与本实例存储独立。
    // 调用期间只读借用输入；生产设备须已完成写入，CPU 写入须由调用方完成同步。
    // 成功后 output 借出 CPU 可读的 Y400 帧，MB、fd 和地址始终由本实例持有。
    // 仅允许读取输出，借用在下次 process、deinit 或销毁前结束；复制描述不延长有效期。
    // 失败时 output 为空，本次结果无效；未初始化返回 -ENODEV，其余错误同 init。
    int process(const VIDEO_FRAME_INFO_S& input, const VIDEO_FRAME_INFO_S*& output);

    // 在处理及输出借用结束后释放资源；可重复调用，之后可以重新初始化。
    void deinit();

private:
    Fec fec;
    Rga rga;
    ImageLayout input_layout;
    MB_BLK corrected_buffer = MB_INVALID_HANDLE;
    int corrected_fd = -1;
    VIDEO_FRAME_INFO_S output_frame = {};
};

} // namespace image_processor
