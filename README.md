# ImageProcessor

面向 RV1126B 的独立图像处理驱动。单个处理实例接收一路视频帧，使用 FEC 完成校正、使用 RGA 完成缩放，并提供 CPU 可读的灰度图借用。

当前阶段：已实现供评审的 FEC 驱动首版，包括标定到网格坐标的计算、Rockchip mesh 转换、同步硬件调用和 mesh 资源管理。完整 ImageProcessor、RGA 缩放及输出借用尚未实现。

本轮实现见 [FEC 接口](src/fec/fec.hpp)、[实现](src/fec/fec.cpp) 和 [实现说明](docs/fec_driver.md)。当前代码待板端测试。

## 输入与输出

- 输入：视频取帧接口返回的 `VIDEO_FRAME_INFO_S`，首版支持 8 位、线性、未压缩 NV12。
- 输出：由本模块持有存储、通过 `cv::Mat` 描述的单通道 8 位线性灰度图。
- 当前 VMD 接入配置：左右目分别校正并缩放到宽 288、高 162；输出尺寸由初始化配置确定。
- 补边、水平镜像、模型归一化、通道展开和 FP16 张量编码由 VMD 的 Algorithm 完成。
- 上层负责视频取帧、双目配对、线程调度和两个模块的组合。

完整契约见 [输入输出契约](docs/io_contract.md)。

## 目录

```text
image_processor/
├── README.md
├── src/fec/     # FEC 接口、坐标计算及硬件资源管理
├── docs/        # 设计与接口契约
└── third_party/ # Rockchip mesh 转换声明
```

## 依赖边界

- Rockchip 公共视频帧及 MB 接口：描述输入、查询缓冲资源，来自 Rockit SDK。
- `libIspFec`：提交校正任务及配置 RV1126B V20 mesh。
- `librga`：执行 AVERAGE 缩放。
- OpenCV：完整 ImageProcessor 的输出计划采用 `cv::Mat`；当前 FEC 驱动的标定映射由内部计算，不依赖 OpenCV。
- Linux：提供硬件驱动和 DMA-BUF 资源机制。

当前 FEC 目标使用 `libIspFec` 完成设备发现、mesh 内存分配与释放、CPU 访问同步和硬件调用；共享分配器的生命周期由模块统一管理。其余依赖在完整 ImageProcessor 接入时引入。本模块与 VMD、相机封装类之间不引用彼此的内部头文件。

本地 SDK 参考位置：`../rv1126b_camera/three_cam_demo/media/out/`。

## 开发顺序

1. 依据输入输出契约，设计初始化、同步处理、输出借用、销毁及失败处理接口。
2. 评审当前 FEC 首版，在板端验证 Rockchip V20 mesh 转换及校正结果。
3. 验证校正精度、缩放结果、资源生命周期和完整处理耗时。
4. 接入 VMD 的 288×162 图像输入，验证完整模型链路。
5. 完成替换后，再移除 VMD 内的旧 ImageProcessor 和 Algorithm 中的 RGA 缩放实现。

不做打桩或本机测试，一切测试留待后续板端执行。
