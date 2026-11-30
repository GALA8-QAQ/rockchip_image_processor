#include "rga.hpp"

namespace image_processor {

Rga::~Rga() { deinit(); }

void Rga::deinit() {
    // Rockchip librga：释放源缓冲的 RGA 导入引用。
    if (source_image.handle) releasebuffer_handle(source_image.handle);
    // Rockchip librga：释放目标缓冲的 RGA 导入引用。
    if (destination_image.handle) releasebuffer_handle(destination_image.handle);
    source_image = {};
    destination_image = {};
}

IM_STATUS Rga::init(const rga_buffer_t& src, const rga_buffer_t& dst) {
    if (source_image.handle || src.fd < 0 || dst.fd < 0 || src.fd == dst.fd ||
        src.format != dst.format) return IM_STATUS_INVALID_PARAM;

    // Rockchip librga：检查图像参数及硬件约束。
    const IM_STATUS checked = imcheck_t(src, dst, {}, {}, {}, {}, 0);
    if (checked != IM_STATUS_NOERROR) return checked;

    // Rockchip librga：将源 DMA-BUF 导入为可复用的 RGA 句柄。
    const rga_buffer_handle_t source_handle =
        importbuffer_fd(src.fd, src.wstride, src.hstride, src.format);
    if (!source_handle) return IM_STATUS_FAILED;

    // Rockchip librga：将目标 DMA-BUF 导入为可复用的 RGA 句柄。
    const rga_buffer_handle_t destination_handle =
        importbuffer_fd(dst.fd, dst.wstride, dst.hstride, dst.format);
    if (!destination_handle) {
        // Rockchip librga：回收本次已导入的源缓冲引用。
        releasebuffer_handle(source_handle);
        return IM_STATUS_FAILED;
    }

    source_image = src;
    source_image.handle = source_handle;
    destination_image = dst;
    destination_image.handle = destination_handle;
    return IM_STATUS_SUCCESS;
}

IM_STATUS Rga::process() {
    if (!source_image.handle) return IM_STATUS_INVALID_PARAM;
    // Rockchip librga：按源、目标尺寸同步执行缩放。
    return imresize(source_image, destination_image, 0, 0,
                    // Rockchip IM2D 宏：组合水平、垂直方向的 AVERAGE 插值选项。
                    IM_INTERP(IM_INTERP_AVERAGE, IM_INTERP_AVERAGE), 1);
}

} // namespace image_processor
