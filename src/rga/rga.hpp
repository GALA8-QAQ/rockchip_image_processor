#pragma once

#include <im2d.hpp>

namespace image_processor {

// 固定源、目标缓冲的同步缩放；同一实例的初始化、处理和销毁由调用方串行执行。
class Rga {
public:
    Rga() = default;
    ~Rga();
    Rga(const Rga&) = delete;
    Rga& operator=(const Rga&) = delete;

    // src、dst 由 wrapbuffer_fd 构造，描述两个不同的、同格式的线性图像缓冲。
    // 目标尺寸在此确定；wstride、hstride 使用 SDK 的像素单位。
    // 调用方持有足够容量的缓冲及 fd，保持其布局和生命周期直到 deinit 或本对象销毁。
    // 成功返回 IM_STATUS_SUCCESS；重复初始化返回 IM_STATUS_INVALID_PARAM。
    // 其余失败返回 SDK 状态；导入失败返回 IM_STATUS_FAILED，可重试。
    IM_STATUS init(const rga_buffer_t& src, const rga_buffer_t& dst);

    // 以双轴 AVERAGE 同步缩放，返回 SDK 状态；未初始化返回 IM_STATUS_INVALID_PARAM。
    // 调用方负责设备访问交接和 CPU 缓存同步；失败时目标内容无效。
    IM_STATUS process();

    // 结束全部处理后释放导入引用；可重复调用，之后可以重新初始化。
    void deinit();

private:
    rga_buffer_t source_image = {};
    rga_buffer_t destination_image = {};
};

} // namespace image_processor
