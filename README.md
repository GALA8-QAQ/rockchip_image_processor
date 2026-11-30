# ImageProcessor

面向 RV1126B 的独立图像处理驱动。单个处理实例接收一路视频帧，使用 FEC 完成校正、使用 RGA 完成缩放，输出图像缓冲及布局。当前 VMD 接入使用 CPU 可读的 Y 通道灰度图。

当前阶段：已实现供评审的单路 ImageProcessor 组合层，以及独立 FEC、RGA 驱动。ImageProcessor 持有校正中间图和灰度输出图，串行完成 FEC 校正、Y 平面 AVERAGE 缩放和 CPU 缓存同步，借出原生灰度帧。

实现见 [ImageProcessor 接口](src/image_processor/image_processor.hpp)、[FEC 接口](src/fec/fec.hpp)、[FEC 说明](docs/fec_driver.md) 和 [RGA 接口](src/rga/rga.hpp)。当前代码待板端测试。

## 输入与输出

- 输入：视频取帧接口返回的 `VIDEO_FRAME_INFO_S`，支持 8 位、线性、未压缩 NV12；单 MB、零偏移，虚高等于实高，虚宽匹配配置的字节行步长。
- 输出：只读借用的 `VIDEO_FRAME_INFO_S`，格式为 Y400（`RK_FMT_YUV400SP`）；CPU 地址位于 `pVirAddr[RK_COLOR_YUV_Y_PLANE]`，MB 可查询 fd，`cv::Mat` 是可选的 CPU 视图适配。
- 输出有效期：成功返回后至下一次 `process`、`deinit` 或销毁前；调用方须先结束读取，处理失败时输出指针为空。
- 当前 VMD 接入配置：左右目分别校正并缩放到宽 288、高 162；输出尺寸由初始化配置确定。
- 补边、水平镜像、模型归一化、通道展开和 FP16 张量编码由 VMD 的 Algorithm 完成。
- 上层负责 Rockit SYS 生命周期、视频取帧、双目配对、线程调度及与 VMD 的组合。

完整契约见 [输入输出契约](docs/io_contract.md)。

## 调用示例

上层先初始化 Rockit SYS，并提供有效的 `correction` 标定配置和 `input` 视频帧。实例初始化一次，逐帧复用；所有实例释放资源后，上层再退出 SYS。

```cpp
#include "image_processor.hpp"

image_processor::ImageProcessor processor;
int result = processor.init(correction, {288, 162, 0});
if (result != 0) return result;

const VIDEO_FRAME_INFO_S* output = nullptr;
result = processor.process(input, output);
if (result != 0) return result;
const auto& frame = output->stVFrame;
const auto* gray = static_cast<const RK_U8*>(frame.pVirAddr[RK_COLOR_YUV_Y_PLANE]);
// 按 frame.u32VirWidth 字节行步长读取 gray；读取结束后才能处理下一帧。
```

输入原帧始终由上层持有，`process` 返回后即可归还采集模块。`deinit` 可重复调用，之后可以重新初始化；析构自动释放资源。

## 目录

```text
image_processor/
├── README.md
├── src/fec/     # FEC 接口、坐标计算及硬件资源管理
├── src/rga/     # 固定缓冲的同步 AVERAGE 缩放
├── src/image_processor/ # 单路组合、Rockit 图像存储及输出借用
├── docs/        # 设计与接口契约
└── third_party/ # Rockchip mesh 转换声明
```

## 依赖边界

- Rockchip 公共视频帧及 MB 接口：描述输入、查询缓冲资源，来自 Rockit SDK。
- `libIspFec`：提交校正任务及配置 RV1126B V20 mesh。
- `librga`：执行 AVERAGE 缩放。
- OpenCV：按上层需要将 CPU 可读缓冲适配为 `cv::Mat`；本项目的三个库均不依赖 OpenCV。
- Linux：提供硬件驱动和 DMA-BUF 资源机制。

`rockchip_fec` 使用 `libIspFec` 完成设备发现、mesh 内存分配与释放、CPU 访问同步和硬件调用；共享分配器的生命周期由模块统一管理。

`rockchip_rga` 独立依赖 `librga`，通过官方 `rga_buffer_t` 接收缓冲描述，初始化时导入两块固定缓冲并检查缩放配置。调用方可用 `wrapbuffer_fd` 构造描述，并负责缓冲存储及 CPU 访问同步；RGA 保存两份描述，`deinit` 或销毁时释放导入引用。它与 FEC、Rockit 和 OpenCV 之间没有构建依赖。

`rockchip_image_processor` 依赖上述两个库和 `librockit`，使用 `MmzAlloc` 分配 NV12 中间图、`MmzAlloc_Cached` 分配灰度输出；RGA 完成后调用 `MmzFlushCache(..., RK_TRUE)` 供 CPU 读取。释放时先解除 RGA、FEC 资源，再回收图像 MB。本模块与 VMD、相机封装类之间不引用彼此的内部头文件。

本地 SDK 参考位置：`../rv1126b_camera/three_cam_demo/media/out/`。

## 开发顺序

1. 评审当前组合层和两驱动，在板端验证 NV12 布局、Rockchip V20 mesh 校正、Y400 AVERAGE 缩放及 CPU 读取结果。
2. 验证校正精度、资源生命周期、多实例行为和完整处理耗时。
3. 接入 VMD 的 288×162 图像输入，验证完整模型链路。
4. 完成替换后，再移除 VMD 内的旧 ImageProcessor 和 Algorithm 中的 RGA 缩放实现。

不做打桩或本机测试，一切测试留待后续板端执行。
