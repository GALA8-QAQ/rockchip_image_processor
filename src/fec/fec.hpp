#pragma once

#include <cstddef>
#include <rk_ispfec_api.h>
#include <rk_ispfec_videobuf.h>

#define FEC_MATRIX_ORDER 3
#define FEC_DISTORTION_COUNT 5
#define FEC_PROJECTION_COLUMNS 4

namespace image_processor {

struct ImageLayout {
    int width = 0;
    int height = 0;
    int stride = 0;  // 字节，0 表示宽度。
};

struct FecConfig {
    ImageLayout input;
    ImageLayout output;
    double K[FEC_MATRIX_ORDER][FEC_MATRIX_ORDER] = {};
    double D[FEC_DISTORTION_COUNT] = {}; // k1、k2、p1、p2、k3。
    double R[FEC_MATRIX_ORDER][FEC_MATRIX_ORDER] = {};
    double P[FEC_MATRIX_ORDER][FEC_PROJECTION_COLUMNS] = {};
};

// 单路 NV12 校正；同一实例的初始化、处理和销毁由调用方串行执行。
class Fec {
public:
    Fec();
    ~Fec();
    Fec(const Fec&) = delete;
    Fec& operator=(const Fec&) = delete;

    // K 对应输入，P 对应输出，R 为原相机到校正相机的旋转；P 第四列忽略。
    // 标定数值由调用方保证。宽高为正偶数，stride 为 0 或不小于宽度的偶数。
    // 成功后复用 mesh；失败释放本次资源，可重试。已初始化返回 -EALREADY。
    // 接口成功返回 0，失败返回 SDK 错误或负 errno。
    int init(const FecConfig& config);

    // 同步借用两个不同的 DMA-BUF，输入只读、输出写入，返回后归还。
    // 缓冲从偏移 0 开始，UV 紧随 stride*height 字节的 Y；总容量至少为其 3/2。
    // 调用方保证布局、容量匹配配置，负责 CPU 同步及其他设备访问的交接。
    // 未初始化返回 -ENODEV，负 fd 或相同 fd 返回 -EINVAL，其余返回 SDK 结果。
    // 失败时输出无效；图像缓冲始终由调用方持有。
    int process(int src_fd, int dst_fd);

    // 结束全部处理后释放上下文和 mesh；可重复调用，之后可以重新初始化。
    void deinit();

private:
    int prepareMesh(const FecConfig& config);

    rk_ispfec_ctx_t* context_ = nullptr;
    rkfec_buffer mesh_ = {};
    bool vb_acquired_ = false;
};

} // namespace image_processor
