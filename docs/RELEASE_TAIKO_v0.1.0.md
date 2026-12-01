# PCSX2x6 太鼓旧框适配版 v0.1.0

为太鼓旧框专门适配的PCS2X2X6Fork, 加入了ASIO支持并修复吞音

面向《太鼓达人14》与 Windows 键盘鼓的首个适配版本，基于 PS2Homebrew-arcade/pcsx2x6。

## 本次改动

- 新增 ASIO 音频后端，支持选择驱动与缓冲帧数，附带启用 ASIO 的 x64 PortAudio 运行库。
- JVS 鼓面输入增加短脉冲锁存、逐通道击打队列与释放间隔，改善高速连打漏触发。
- Windows 字母/数字键盘鼓使用独立原始输入线程；SDL/XInput 增加约 1ms 目标周期的独立采集。
- D3D12 最大帧延迟设为 1；Vulkan 限制 GPU 排队，并在扩展可用时限制未退役呈现。
- 默认使用低延迟音频同步，改善欠载处理；暂停、读档及失焦清理残留输入。
- 在关于窗口及说明中加入太鼓适配版标识；停用上游自动更新。

## 下载与使用

下载 `PCSX2x6-Taiko-v0.1.0-windows-x64.zip`，解压到一个新目录，运行 `pcsx2-qt.exe`。

1. 自行安装 x64 ASIO 驱动，例如 ASIO4ALL v2。
2. 在音频设置选择 **ASIO** 与对应驱动，缓冲帧数建议从 **128** 开始；仍需在驱动面板选择实际输出设备。
3. 完成 BIOS、游戏目录及 JVS 鼓面按键配置。键盘鼓优先使用 D/F/J/K 等字母键。
4. JVS 脉冲维持默认 1 帧，需要时可设 2 帧。音频扩展保持关闭，并使用 LowLatency 同步模式。

发布包为独立便携版，不包含 BIOS、游戏、ASIO4ALL 安装程序、个人按键配置、存档或日志。保留整个解压目录，不要单独移动 EXE。

## 验证与限制

Windows x64 Release 完整构建通过；173 项自动测试通过，包含 16 项输入与音频专项测试。ASIO4ALL v2 完成短时静音回调测试；用户已反馈本机构建可以使用。

每通道击打队列容量为 32。客体高低电平采样仍有吞吐上限，持续超速会增加排队延迟或溢出；不承诺任意速度的连打都无损。未测量端到端物理延迟，最小缓冲的稳定性取决于声卡与驱动。完整技术记录见仓库 `docs/TAIKO_LOW_LATENCY.md`。

## 源码与许可

保留 PCSX2、PCSX2x6 与第三方项目署名。模拟器源码按 GPL-3.0-or-later 发布；对应源码可通过此 Release 的源码压缩包获取。`PCSX2x6-Taiko-v0.1.0-asio-source.zip` 包含构建 ASIO 运行库所用的 PortAudio 19.7.0、采用 GPLv3 选项的 Steinberg ASIO SDK 2.3.4 与构建脚本。运行包附带 GPL 与第三方许可，`BUILD-INFO.txt` 记录精确源码提交，`SHA256SUMS.txt` 用于核对下载文件。

ASIO is a trademark and software of Steinberg Media Technologies GmbH.
