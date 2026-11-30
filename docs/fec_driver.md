# FEC 驱动

核心流程集中在 [fec.cpp](../src/fec/fec.cpp) 前部：

1. `init` 填写 Rockchip 配置，提供生成的 mesh，调用 `rk_ispfec_api_init`。
2. `process` 把输入、输出 DMA-BUF fd 交给 `rk_ispfec_api_process`，返回 SDK 结果。
3. `deinit` 调用 `rk_ispfec_api_deinit`，随后通过 SDK 释放 mesh，关闭导出的 DMA-BUF fd；析构调用同一流程。

实例直接持有 SDK 上下文和 `rkfec_buffer`。初始化失败使用同一释放流程，之后可以重试；`deinit` 可重复调用，之后可以重新初始化。同一实例由调用方串行使用。

`FecConfig::input` 和 `output` 各用一个 `ImageLayout` 表达图像布局，包含宽、高和字节行步长；步长为 0 时使用宽度。

## 初始化时生成 mesh

`Fec::prepareMesh` 为当前实例准备 `mesh_`，失败时由 `init` 统一调用 `deinit` 回收已取得的资源。

```text
calcFecMeshSize → 计算网格节点的原图坐标
               → 分配 mesh DMA-BUF
               → genFecMeshFromFloatMesh → 提交给 FEC
```

`calcFecMeshSize` 决定节点数、间距和 mesh 容量。网格间距与 SDK 按输出宽度选择的密度一致：小于 512 为 4×4，小于 1920 为 16×8，其余为 32×16。

本模块计算 `H = inverse(P.leftCols(3) * R)`。每个目标节点先经 H 反投影、归一化，再应用 `D = [k1,k2,p1,p2,k3]` 的径向与切向畸变，最后用 K 的焦距和光心得到原图坐标。P 第四列不参与计算，标定数值由调用方保证。

数学函数按实际依赖传参：`inverseProjection` 接收 P、R，输出 H；`generateCoordinates` 接收 K、D、H 和网格信息，写入浮点坐标数组。

临时 float X/Y 坐标交给 Rockchip 的 `genFecMeshFromFloatMesh` 编码为 V20 mesh，之后释放。逐帧复用该 mesh。生产代码不依赖 OpenCV。

## 必需的驱动操作

mesh 的分配与映射复用 `rk_ispfec_api_vb_alloc`，释放与解除映射复用 `rk_ispfec_api_vb_free`。`rk_ispfec_api_vb_init` 负责发现并打开 FEC 设备，本模块无需指定 DMA heap 路径。

SDK 的 vb 接口使用共享设备 fd。`Fec::init` 在锁内取得一个使用引用，首个使用者调用 `vb_init`；`deinit` 完成本实例的清理后归还引用，最后一个使用者调用 `vb_deinit`。引用覆盖 mesh 分配到释放的完整过程，包括初始化失败；实例只记录自己是否已取得引用。锁仅用于共享引用的增减及设备打开、关闭。

`prepareMesh` 直接调用 `vb_alloc`，所有资源清理集中在 `deinit`。多个实例各自持有使用引用，分配、释放和逐帧处理期间，共享设备 fd 保持有效。

当前 SDK 的 `vb_free` 将 `rkfec_buffer` 首字段传给 `RKFEC_CMD_BUF_DEL`，因此释放前将 `handle` 填为该缓冲的 `dmabuf_fd`。SDK 释放驱动引用及映射后，调用方仍须关闭导出的 fd。SDK 在 mmap 失败时已填写的部分资源也走这一清理路径。此兼容处理依据 [SDK 分配与释放实现](https://github.com/jwinarske/rkaiq/blob/704c73a6ed53572cbffd712a08347608c110aca0/IspFec/src/rk_ispfec_videobuf.c#L128) 及相同 ioctl ABI 的 [Rockchip 内核实现](https://github.com/rockchip-linux/kernel/blob/77168c8d5ab82399f65a80e9f807b50ba37cf483/drivers/media/platform/rockchip/fec/fec_offline.c#L826)。

SDK 释放失败时，本模块补充解除仍有效的 CPU 映射并关闭导出 fd；驱动引用的释放由 SDK 及设备关闭流程处理。

CPU 写入使用 SDK 的 `vb_sync_start/end`，遇到 `EINTR/EAGAIN` 时重试。每个实例独立持有 mesh，输入和输出图像仍由调用方持有；图像布局、借用期限及同步要求见 [fec.hpp](../src/fec/fec.hpp)。

入口检查外部 NV12 尺寸、步长及 SDK 容量表示范围；资源申请和 SDK 调用失败时回收已取得的资源。

## 目标构建

SDK 默认路径为 `../rv1126b_camera/three_cam_demo/media/out`，使用 ARM32 Linux 工具链：

```sh
cmake -S . -B build-arm \
  -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=arm \
  -DCMAKE_CXX_COMPILER=/path/to/arm-rockchip1240-linux-gnueabihf-g++ \
  -DROCKCHIP_SDK_ROOT=/path/to/media/out
cmake --build build-arm
```

产物为 `rockchip_fec` 静态库，链接 `libIspFec`。转换声明来源见 [third_party 记录](../third_party/rockchip_fec/README.md)。

本版未执行测试。一切测试留待后续板端进行。
