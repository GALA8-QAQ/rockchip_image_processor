# ImageProcessor

面向 RV1126B 的独立图像处理驱动。单个处理实例接收一路视频帧，使用 FEC 完成校正、使用 RGA 完成缩放，输出图像缓冲及布局。当前 VMD 接入使用 CPU 可读的 Y 通道灰度图。

当前阶段：已实现供评审的独立 FEC 和 RGA 驱动首版。FEC 负责标定到网格坐标的计算、Rockchip mesh 转换、同步校正和 mesh 资源管理；RGA 在初始化时固定输入输出缓冲及尺寸，逐帧同步执行 AVERAGE 缩放。完整 ImageProcessor 的组合、图像存储和输出借用尚未实现。

实现见 [FEC 接口](src/fec/fec.hpp)、[FEC 说明](docs/fec_driver.md) 和 [RGA 接口](src/rga/rga.hpp)。当前代码待板端测试。

## 输入与输出

- 输入：视频取帧接口返回的 `VIDEO_FRAME_INFO_S`，首版支持 8 位、线性、未压缩 NV12。
- 输出：由 ImageProcessor 持有的图像缓冲及其尺寸、格式、步长；当前 VMD 使用单通道 8 位线性灰度图，`cv::Mat` 是可选的 CPU 视图适配。
- 当前 VMD 接入配置：左右目分别校正并缩放到宽 288、高 162；输出尺寸由初始化配置确定。
- 补边、水平镜像、模型归一化、通道展开和 FP16 张量编码由 VMD 的 Algorithm 完成。
- 上层负责视频取帧、双目配对、线程调度和两个模块的组合。

完整契约见 [输入输出契约](docs/io_contract.md)。

## 目录

```text
image_processor/
├── README.md
├── src/fec/     # FEC 接口、坐标计算及硬件资源管理
├── src/rga/     # 固定缓冲的同步 AVERAGE 缩放
├── docs/        # 设计与接口契约
└── third_party/ # Rockchip mesh 转换声明
```

## 依赖边界

- Rockchip 公共视频帧及 MB 接口：描述输入、查询缓冲资源，来自 Rockit SDK。
- `libIspFec`：提交校正任务及配置 RV1126B V20 mesh。
- `librga`：执行 AVERAGE 缩放。
- OpenCV：按上层需要将 CPU 可读缓冲适配为 `cv::Mat`；FEC 和 RGA 驱动均不依赖 OpenCV。
- Linux：提供硬件驱动和 DMA-BUF 资源机制。

`rockchip_fec` 使用 `libIspFec` 完成设备发现、mesh 内存分配与释放、CPU 访问同步和硬件调用；共享分配器的生命周期由模块统一管理。

`rockchip_rga` 独立依赖 `librga`，通过官方 `rga_buffer_t` 接收缓冲描述，初始化时导入两块固定缓冲并检查缩放配置。调用方可用 `wrapbuffer_fd` 构造描述，并负责缓冲存储及 CPU 访问同步；RGA 保存两份描述，销毁时释放导入引用。它与 FEC、Rockit 和 OpenCV 之间没有构建依赖。

Rockit 帧适配及图像存储在完整 ImageProcessor 接入时引入。本模块与 VMD、相机封装类之间不引用彼此的内部头文件。

本地 SDK 参考位置：`../rv1126b_camera/three_cam_demo/media/out/`。

## 开发顺序

1. 依据输入输出契约，设计初始化、同步处理、输出借用、销毁及失败处理接口。
2. 评审当前 FEC、RGA 首版，在板端验证 Rockchip V20 mesh 校正和 AVERAGE 缩放。
3. 验证校正精度、缩放结果、资源生命周期和完整处理耗时。
4. 接入 VMD 的 288×162 图像输入，验证完整模型链路。
5. 完成替换后，再移除 VMD 内的旧 ImageProcessor 和 Algorithm 中的 RGA 缩放实现。

不做打桩或本机测试，一切测试留待后续板端执行。
