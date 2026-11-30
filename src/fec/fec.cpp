#include "fec.hpp"

#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstring>
#include <linux/videodev2.h>
#include <memory>
#include <mutex>
#include <new>
#include <sys/mman.h>
#include <unistd.h>

#include <rkAlgoGenFecMesh.h>

#define FEC_NV12_SUBSAMPLING 2
#define FEC_NV12_SIZE_NUMERATOR 3
#define FEC_COARSE_MESH_MIN_WIDTH 1920
#define FEC_MEDIUM_MESH_MIN_WIDTH 512
#define FEC_NEUTRAL_CHROMA 128

namespace image_processor {

// 当前 SDK 的 vb 接口使用内部共享 fd，未使用的 fd 参数传 0。
static std::mutex vb_mutex;
static size_t vb_users = 0;

static bool validNv12(int width, int height, int stride);

Fec::Fec() { mesh_.dmabuf_fd = -1; }
Fec::~Fec() { release(); }

int Fec::init(const FecConfig& config) {
    if (context_) return -EALREADY;

    rk_ispfec_cfg_t cfg;
    // libIspFec：填入 FEC 默认配置。
    ISP_FEC_CONFIG_INIT(cfg);
    cfg.in_width = config.input.width;
    cfg.in_height = config.input.height;
    cfg.out_width = config.output.width;
    cfg.out_height = config.output.height;
    cfg.in_stride = config.input.stride ? config.input.stride : config.input.width;
    cfg.out_stride = config.output.stride ? config.output.stride : config.output.width;
    cfg.in_fourcc = cfg.out_fourcc = V4L2_PIX_FMT_NV12;
    cfg.bg_val.bg_u = cfg.bg_val.bg_v = FEC_NEUTRAL_CHROMA;
    cfg.mesh_upd_mode = RK_ISPFEC_UPDATE_MESH_FROM_BUFFER;

    if (!validNv12(cfg.in_width, cfg.in_height, cfg.in_stride) ||
        !validNv12(cfg.out_width, cfg.out_height, cfg.out_stride)) return -EINVAL;

    {
        std::lock_guard<std::mutex> lock(vb_mutex);
        if (vb_users == 0) {
            // libIspFec：查找并打开共享的 FEC 缓冲分配设备。
            const int result = rk_ispfec_api_vb_init();
            if (result != 0) return result;
        }
        ++vb_users;
        vb_acquired_ = true;
    }
    int result = prepareMesh(config);
    if (result == 0) {
        cfg.mesh_info.dmaFd = mesh_.dmabuf_fd;
        cfg.mesh_info.vir_addr = mesh_.map;
        cfg.mesh_info.size = static_cast<int>(mesh_.size);
        try {
            // libIspFec：用图像配置和 mesh 创建 FEC 上下文。
            context_ = rk_ispfec_api_init(&cfg);
            if (!context_) result = -EIO;
        } catch (const std::bad_alloc&) {
            result = -ENOMEM;
        }
    }
    if (result != 0) release();
    return result;
}

int Fec::process(int src_fd, int dst_fd) {
    if (!context_) return -ENODEV;
    if (src_fd < 0 || dst_fd < 0 || src_fd == dst_fd) return -EINVAL;
    // libIspFec：同步执行一帧硬件校正。
    return rk_ispfec_api_process(context_, src_fd, dst_fd);
}

void Fec::release() {
    if (!vb_acquired_) return;
    // libIspFec：销毁 FEC 上下文。
    if (context_) rk_ispfec_api_deinit(context_);
    if (mesh_.dmabuf_fd >= 0) {
        const int dma_fd = mesh_.dmabuf_fd;
        // 当前 SDK 用首字段传递 BUF_DEL 的 fd；导出 fd 由调用方关闭。
        mesh_.handle = static_cast<uint32_t>(dma_fd);
        // libIspFec：释放 mesh 的驱动引用和 CPU 映射。
        if (rk_ispfec_api_vb_free(0, &mesh_) != 0 && mesh_.map && mesh_.map != MAP_FAILED)
            munmap(mesh_.map, static_cast<size_t>(mesh_.size));
        close(dma_fd);
    }
    context_ = nullptr;
    mesh_ = {};
    mesh_.dmabuf_fd = -1;
    std::lock_guard<std::mutex> lock(vb_mutex);
    vb_acquired_ = false;
    // libIspFec：关闭共享的 FEC 缓冲分配设备。
    if (--vb_users == 0) rk_ispfec_api_vb_deinit(0);
}

static bool validNv12(int width, int height, int stride) {
    if (width <= 0 || height <= 0 || stride < width ||
        width % FEC_NV12_SUBSAMPLING || height % FEC_NV12_SUBSAMPLING ||
        stride % FEC_NV12_SUBSAMPLING) return false;
    // SDK 用 int 计算 width*height*3/2，除法之前的乘法也须能表示。
    return uint64_t(width) * height * FEC_NV12_SIZE_NUMERATOR <= INT_MAX &&
           uint64_t(stride) * height / FEC_NV12_SUBSAMPLING * FEC_NV12_SIZE_NUMERATOR <= INT_MAX;
}

// H = inverse(P.leftCols(3) * R)，将输出像素反投影到原相机射线。
static void inverseProjection(const double P[FEC_MATRIX_ORDER][FEC_PROJECTION_COLUMNS],
                              const double R[FEC_MATRIX_ORDER][FEC_MATRIX_ORDER],
                              double H[FEC_MATRIX_ORDER][FEC_MATRIX_ORDER]) {
    double A[FEC_MATRIX_ORDER][FEC_MATRIX_ORDER] = {};
    for (int row = 0; row < FEC_MATRIX_ORDER; ++row) {
        for (int col = 0; col < FEC_MATRIX_ORDER; ++col) {
            for (int k = 0; k < FEC_MATRIX_ORDER; ++k) A[row][col] += P[row][k] * R[k][col];
        }
    }
    const double a = A[0][0], b = A[0][1], c = A[0][2];
    const double d = A[1][0], e = A[1][1], f = A[1][2];
    const double g = A[2][0], h = A[2][1], i = A[2][2];
    const double inv_det = 1.0 / (a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g));
    H[0][0] = (e * i - f * h) * inv_det;
    H[0][1] = (c * h - b * i) * inv_det;
    H[0][2] = (b * f - c * e) * inv_det;
    H[1][0] = (f * g - d * i) * inv_det;
    H[1][1] = (a * i - c * g) * inv_det;
    H[1][2] = (c * d - a * f) * inv_det;
    H[2][0] = (d * h - e * g) * inv_det;
    H[2][1] = (b * g - a * h) * inv_det;
    H[2][2] = (a * e - b * d) * inv_det;
}

static void generateCoordinates(const double K[FEC_MATRIX_ORDER][FEC_MATRIX_ORDER],
                                const double D[FEC_DISTORTION_COUNT],
                                const double H[FEC_MATRIX_ORDER][FEC_MATRIX_ORDER],
                                const RKALGO_FEC_INFO_S& info,
                                float* map_x, float* map_y) {
    const double k1 = D[0], k2 = D[1], p1 = D[2];
    const double p2 = D[3], k3 = D[4];
    for (uint32_t row = 0; row < info.meshH; ++row) {
        const double v = static_cast<double>(row) * info.meshStepH;
        for (uint32_t col = 0; col < info.meshW; ++col) {
            const double u = static_cast<double>(col) * info.meshStepW;
            const double z = H[2][0] * u + H[2][1] * v + H[2][2];
            const double x = (H[0][0] * u + H[0][1] * v + H[0][2]) / z;
            const double y = (H[1][0] * u + H[1][1] * v + H[1][2]) / z;
            const double r2 = x * x + y * y;
            const double radial = 1.0 + r2 * (k1 + r2 * (k2 + r2 * k3));
            const double xd = x * radial + 2.0 * p1 * x * y + p2 * (r2 + 2.0 * x * x);
            const double yd = y * radial + p1 * (r2 + 2.0 * y * y) + 2.0 * p2 * x * y;
            const size_t index = static_cast<size_t>(row) * info.meshW + col;
            map_x[index] = static_cast<float>(K[0][0] * xd + K[0][2]);
            map_y[index] = static_cast<float>(K[1][1] * yd + K[1][2]);
        }
    }
}

int Fec::prepareMesh(const FecConfig& config) {
    RKALGO_FEC_INFO_S info{};
    info.srcW = config.input.width;
    info.srcH = config.input.height;
    info.dstW = config.output.width;
    info.dstH = config.output.height;
    info.enFecVersion = RKALGO_FEC_VERSION_1126B;
    // 与 libIspFec 按输出宽度选择的网格密度一致。
    info.enMeshStepOpt = config.output.width >= FEC_COARSE_MESH_MIN_WIDTH ? RKALGO_MESH_STEP_32x16 :
                         config.output.width >= FEC_MEDIUM_MESH_MIN_WIDTH ? RKALGO_MESH_STEP_16x8 :
                                                                          RKALGO_MESH_STEP_4x4;
    // Rockchip FEC mesh 算法：计算网格尺寸和缓冲字节数。
    int result = calcFecMeshSize(&info);
    if (result != 0) return result;
    if (info.u64FecMeshBufSize > INT_MAX) return -EOVERFLOW;

    const size_t nodes = static_cast<size_t>(info.meshW) * info.meshH;
    std::unique_ptr<float[]> map_x(new (std::nothrow) float[nodes]);
    std::unique_ptr<float[]> map_y(new (std::nothrow) float[nodes]);
    if (!map_x || !map_y) return -ENOMEM;
    double H[FEC_MATRIX_ORDER][FEC_MATRIX_ORDER];
    inverseProjection(config.P, config.R, H);
    generateCoordinates(config.K, config.D, H, info, map_x.get(), map_y.get());

    // libIspFec：通过 FEC 设备申请并映射 mesh DMA 缓冲。
    result = rk_ispfec_api_vb_alloc(0, static_cast<uint32_t>(info.u64FecMeshBufSize), &mesh_);
    if (result != 0) return result;
    do {
        // libIspFec：开始 mesh DMA 缓冲的 CPU 写访问。
        result = rk_ispfec_api_vb_sync_start(mesh_.dmabuf_fd, true);
    } while (result < 0 && (errno == EINTR || errno == EAGAIN));
    if (result < 0) return -errno;
    RKALGO_FEC_MESH_S output{};
    output.pu8FecMesh = static_cast<uint8_t*>(mesh_.map);
    // Rockchip FEC mesh 算法：将浮点映射坐标编码为 V20 mesh。
    result = genFecMeshFromFloatMesh(&info, map_x.get(), map_y.get(), &output);
    int sync_result;
    do {
        // libIspFec：结束 mesh DMA 缓冲的 CPU 写访问并同步缓存。
        sync_result = rk_ispfec_api_vb_sync_end(mesh_.dmabuf_fd, true);
    } while (sync_result < 0 && (errno == EINTR || errno == EAGAIN));
    if (result != 0) return result;
    return sync_result < 0 ? -errno : 0;
}

} // namespace image_processor
