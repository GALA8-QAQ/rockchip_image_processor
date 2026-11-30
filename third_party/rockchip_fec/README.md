# Rockchip FEC mesh 转换声明

这两个头文件提供 `calcFecMeshSize`、`genFecMeshFromFloatMesh` 及其参数类型，供 FEC 实现链接 `libIspFec` 中已有的转换函数。它们属于厂商私有声明，仅作为本模块的构建依赖。

来源：Rockchip RKAIQ 源码镜像 [jwinarske/rkaiq](https://github.com/jwinarske/rkaiq)，固定提交 `704c73a6ed53572cbffd712a08347608c110aca0`。文件保留上游原文和 GBK 编码，未修改；Git blob SHA 已核对。

| 文件 | 上游路径 | Git blob SHA |
| --- | --- | --- |
| `include/rkAlgoGenFecMesh.h` | [IspFec/include_prv/gen-mesh/rkAlgoGenFecMesh.h](https://github.com/jwinarske/rkaiq/blob/704c73a6ed53572cbffd712a08347608c110aca0/IspFec/include_prv/gen-mesh/rkAlgoGenFecMesh.h) | `4e925357a862f5d6de65a2d5ef03a842316874ac` |
| `include/rkAlgoGenMeshComm.h` | [IspFec/include_prv/gen-mesh/rkAlgoGenMeshComm.h](https://github.com/jwinarske/rkaiq/blob/704c73a6ed53572cbffd712a08347608c110aca0/IspFec/include_prv/gen-mesh/rkAlgoGenMeshComm.h) | `86c19559a365ab99d9fbceaa00bd6b305828696f` |

当前核对对象是 RV1126B ARM32 SDK 的 `libIspFec`，公共 API 版本为 4.0.4，启用 `RKFEC_HW_V20`。共享库 SHA-256 为 `850e335f6f872fdcdc204d2a77a0c47c3b9fe71e24fe40bb5a353da6df7fa925`。已核对转换符号、枚举值及 ARM32 结构布局；更换 SDK 时应重新核对这些私有声明与库的匹配关系。

上游头文件中的 OpenCV 声明仅在 Windows 条件分支启用，Linux FEC 构建不依赖 OpenCV。
