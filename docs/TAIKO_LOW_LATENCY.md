# PCSX2x6《太鼓达人14》低延迟改造

## 基线与状态

本地工作副本：`F:\gitclones\pcsx2x6-low-latency`。
上游：`PS2Homebrew-arcade/pcsx2x6`，基线 `253df1c6c0729fb681303c3c0716aa8fcbf698ac`。
发布仓库：`TNTfish/pcsx2x6`，首个太鼓适配版本为 `taiko-v0.1.0`。原有模拟器安装与 INI 没有被覆盖。

为太鼓旧框专门适配的PCS2X2X6Fork, 加入了ASIO支持并修复吞音

2026-12-01：完整 Windows x64 Release 已编译、链接并部署，包含 Qt 界面、VMManager、全部输入/渲染改动和 ASIO 后端。程序配置启动检查返回 0；完整构建中的 3 个测试程序、共 173 项测试全部通过，其中输入与音频改造测试为 16 项。这里的测试与静音设备测试不能代替《太鼓14》实机游玩验证，也不能证明敲击到画面/声音的端到端延迟。

可运行程序：`F:\gitclones\pcsx2x6-low-latency\bin\pcsx2-qt.exe`。同目录的 `portable.txt` 让此版本使用独立配置；本机新建配置已选择 `ASIO4ALL v2`、128 帧、LowLatency 和立体声。首次运行仍需完成 BIOS、游戏目录与鼓面按键设置。运行时需要整个 bin 目录，不能单独移走 EXE。

发布包附带 `SHA256SUMS.txt`；包内 `BUILD-INFO.txt` 记录源码提交与运行程序校验值。发布包从公共运行文件生成，不包含本机 INI、BIOS、游戏、存档或日志。自动更新已停用，避免覆盖本 fork 的改动。

## 核心路径、原问题和修改

| 路径 | 原行为与修改 |
| --- | --- |
| `pcsx2/DEV9/ACJV.cpp`、`ACJV_Inputs.h` | 太鼓使用 JVS `READ_INP_ANALOG` / `0x22` 的八个模拟量通道，不是 `0x20` 开关位。原先按下/释放直接覆盖 `0xffff/0`；现在每个通道保存独立击打队列，在客体实际读取时输出脉冲。 |
| `pcsx2/DEV9/JVSPulseLatch.h` | 新增有界状态机：Idle → High → Low → Idle。高电平从首次客体读取开始计时，VSync 计数与 EE 仿真周期同时满足才结束；释放状态至少覆盖一个客体读取帧。 |
| `pcsx2/Input/InputManager.cpp` | 按来源键识别新按下边沿，松开不会撤销已排队的击打。JVS 读取前消费采集队列；普通按键、快捷键延后到常规 CPU 输入处理阶段，避免在 JVS 包处理内执行重置/载入等操作。队列溢出计数、告警并释放状态。 |
| `pcsx2/Input/RawKeyboardInput.h`、`pcsx2-qt/DisplayWidget.cpp` | Windows 新增独立消息线程接收原始键盘事件，处理字母 A–Z 和数字 0–9；窗口键盘事件仍负责其他键、普通映射及绑定界面。覆盖到的鼓键只走一条击打路径，防止重复计数。窗口失焦清理输入。 |
| `pcsx2/Input/SDLInputSource.cpp` | 独立线程以约 1ms 目标周期调用 `SDL_UpdateGamepads()`，事件监听器只复制事件。连接、断开和击打保持队列顺序；JVS 读取遇到设备变化时等待常规输入阶段处理，防止在包读取中触发设备回调。暂停清空击打时保留设备变化。SDL 事件泵、设备管理、映射仍在原所属线程。 |
| `pcsx2/Input/XInputSource.cpp` | 约 1ms 采集状态变化并保留顺序。未连接设备探测降至约每秒一次；线程退出后才卸载 XInput 库。 |
| `pcsx2/Input/InputEventQueue.h`、`InputPollingThread.h` | 固定容量、多生产者安全队列；绝对时间周期调度、停止通知和 join。1000Hz 是调度目标，不保证 USB、驱动或 Windows 实际交付频率。 |
| `pcsx2/VMManager.cpp` | 暂停、重置、读档时清理积压脉冲和捕获事件；每次 VSync 推进客体输入帧。 |
| `pcsx2/GS/Renderers/DX12/GSDevice12.cpp` | 使用等待式交换链，`SetMaximumFrameLatency(1)`；呈现前等待可用槽，重建/调整尺寸保留创建标志并回收句柄。 |
| `pcsx2/GS/Renderers/Vulkan/GSDeviceVK.cpp`、`VKSwapChain.cpp` | 等待上一次呈现提交的 GPU 围栏；支持 swapchain maintenance 扩展时再等待呈现围栏，将应用侧未退役呈现限制为一次。保持必要的交换链图像和命令资源数量。 |
| `pcsx2/Host/AudioStream.cpp`、`CubebAudioStream.cpp` | 共用低延迟模式：欠载补静音，不再把剩余采样粗暴拉长；读写音频环形队列时对对端位置使用 acquire；生产者过载丢弃新块，避免改写消费者游标。Cubeb 继续使用现有最小延迟查询和失败后重试路径。 |
| `pcsx2/Host/ASIOAudioStream.cpp` | 新增动态 PortAudio ASIO 后端，枚举 ASIO 驱动、选择合法帧数、输出实际驱动延迟。所有驱动控制调用放在同一专用线程，维持 ASIO/COM 线程归属。回调不分配、加锁或写日志。 |
| `pcsx2/Host/AudioDeviceResampler.h` | 如果声卡拒绝游戏的 64kHz，则优先尝试 48kHz、44.1kHz，再尝试驱动默认值；预计算 FIR 相位表，固定存储执行立体声重采样，保持音调和时长。 |
| `pcsx2/Config.h`、`pcsx2/Host/AudioStreamTypes.h` | 新配置默认：`VsyncQueueSize=1`，同步模式 LowLatency，软件目标 10ms，设备请求 10ms。已保存配置继续保留其原值；ASIO 通过独立帧数配置控制。 |

## 配置与使用

控制器设置的 Taiko Drum 页新增 `Pulse hold (VSync periods)`，范围 1–2，默认 1。音频设置新增 ASIO 后端与 `ASIO Buffer (frames)`：0 采用驱动首选值，默认请求 64，亦可选择 128、256 等。ASIO 当前只支持立体声，关闭音频扩展。

对现有配置手动选择 LowLatency；更改默认值不会自动覆盖已保存的 TimeStretch。以下是需要合并到现有 INI 的相关键，勿用整个片段覆盖原文件：

```ini
[JVS]
DrumPulseFrames = 1

[SPU2/Output]
Backend = ASIO
DeviceName = ASIO4ALL v2
SyncMode = LowLatency
ExpansionMode = Disabled
LowLatencyBufferMS = 10
ASIOBufferFrames = 128

[EmuCore/GS]
VsyncQueueSize = 1
```

`DrumPulseFrames` 与鼓面按键映射使用同一个 `[JVS]` 输入配置节。软件目标缓冲、驱动实际输出延迟、游戏自身处理时间与显示器延迟分别累计。环形缓冲容量是上限，不等于稳定运行时实际占用。TimeStretch、音频扩展、大驱动安全缓冲仍会增加延迟。

Windows 键盘鼓优先绑定普通英文字母，例如 D/F/J/K。标点、功能键、数字小键盘等仍使用窗口键盘事件队列，尚未移到原始键盘线程。原始线程只改善本程序收到事件后的处理，不能恢复控制器固件或 USB 主机从未上报的短脉冲。DirectInput 本轮仍保留原轮询方式。

## 必须保留的时序限制

长脉冲与同通道无限高速连打无法同时满足：60Hz 客体若只能每帧读一次，一个高帧再加一个低帧理论上最多每通道约 30 次/秒；高两帧加低一帧约 20 次/秒。完整周期的仿真时间检查可能将临界点推迟到再下一次采样，因此实际吞吐可低于这个理论上限。四个鼓面通道可并行，不同通道不会互相合并。

每通道最多积压 32 次，超过后计数和告警；持续超过客体读取能力会增加排队延迟并最终丢弃，不承诺任意高速都无损。1 周期约 16.7ms，2 周期约 33.3ms，不能把“至少一个完整周期”描述为固定 20ms。按仿真周期计时，在暂停或慢速模拟时不等于墙上时钟毫秒。

Vulkan 无 maintenance 扩展时只能限制 GPU 提交，不能保证窗口系统/合成器只缓存一帧；呈现围栏退役也不等于像素已被显示器扫描。D3D12 的队列限制同样不是端到端 1 帧保证。

## 构建 ASIO 运行库

仓库只包含 PortAudio v19.7.0 的公开头文件和许可。发布运行库使用 Steinberg ASIO SDK 2.3.4 的 GPLv3 选项；Release 单独附带所用 PortAudio 与 SDK 源码及构建脚本。早期本机验证使用的 SDK 2.3.3 运行库不用于公开发布。

本机已下载并构建：

- PortAudio：`F:\gitclones\portaudio-build-source\portaudio-19.7.0`
- Steinberg ASIO SDK 2.3.3：`F:\gitclones\asiosdk-2.3.3\asiosdk_2.3.3_2019-06-14`
- 已构建 DLL：`F:\gitclones\portaudio-build-source\build-asio\Release\portaudio_x64.dll`
- 已通过仓库脚本重建的运行库：`F:\gitclones\pcsx2x6-low-latency\build-latency-runtime\portaudio.dll`
- 运行库 SHA256：`150A18B9F046C4EDAD97571DA76F78F41F13E20BC5FB92A7ABDF0BAF142DEEFF`

```powershell
.\tools\build-asio.ps1 `
  -PortAudioSource F:\gitclones\portaudio-build-source\portaudio-19.7.0 `
  -ASIOSDKRoot F:\gitclones\asiosdk-2.3.3\asiosdk_2.3.3_2019-06-14
```

上面的命令记录早期本机构建。公开发布时，解压 Release 的 ASIO 源码附件，并使用其中的 SDK 2.3.4 与 PortAudio 19.7.0：

```powershell
.\tools\build-asio.ps1 `
  -PortAudioSource <PortAudio-19.7.0目录> `
  -ASIOSDKRoot <ASIOSDK目录> `
  -OutputDirectory .\build-latency-runtime-gpl
```

发布运行库 SHA256：`9D55977D8A73A30A94BCCA0386BD1E8DFF3EDDC3309F8CC7B5BACE4D0F9064AE`。仅有 ASIO4ALL 驱动 DLL 不够；模拟器还需要这个启用 ASIO 的 x64 PortAudio DLL。完整模拟器构建使用仓库现有 MSBuild/CMake 流程与对应全部依赖。

## 完整 Release 构建

本机使用 Visual Studio 2022/MSVC 19.44，官方 PCSX2 Windows 依赖包已解压到 `deps`，其中 Qt 版本为 6.12.1。依赖包 SHA256 已与发布资产元数据核对：`03BE6F4CFA0BB4F235B5D1FBB3DBCC7B0F405873DCEF6CA0F60CBA783A45D546`。

```powershell
.\tools\build-low-latency.ps1
```

脚本配置 x64 Release、编译项目、部署依赖库，再把已构建的 ASIO PortAudio DLL 放进 bin。默认使用 8 路编译；可用 `-Parallel` 调整。已有编译对象支持增量构建，原安装目录没有被改写。

完整测试使用以下命令。Visual Studio 是多配置生成器，CTest 必须显式指定 `-C Release`：

```powershell
cmake --build build-release --config Release --parallel 8 --target common_test core_test input_pipeline_test
$env:PATH = "$PWD\bin;$env:PATH"
ctest --test-dir build-release/tests/ctest -C Release --output-on-failure
```

构建日志：`build-latency/build-release.log`；通过的完整测试日志：`build-latency/ctest-release.log`。使用新版本自己的配置执行 `pcsx2-qt.exe -testconfig -earlyconsolelog`，确认资源、运行库及配置初始化后正常退出，返回值为 0。尚未运行真实游戏、测量输入到声音的物理延迟，亦未在 Vulkan/D3D12 上进行游戏呈现验收。

## 自动验证与硬件记录

无需完整模拟器依赖即可构建测试：

```powershell
cmake -S tests/ctest/input -B build-input-tests -G "Visual Studio 17 2022" -A x64
cmake --build build-input-tests --config Release --parallel 4
ctest --test-dir build-input-tests -C Release --output-on-failure
```

独立配置还编译 ASIO、XInput、ACJV、共用 AudioStream、D3D12、Vulkan 的 7 个实际源文件。提供 SDL3 开发包的 include 目录后，再编译 InputManager.cpp、SDLInputSource.cpp；本机这 9 个文件均已编译通过。这不等于链接并启动完整模拟器。普通完整构建的 `unittests` 也包含这些输入/重采样测试。

```powershell
cmake -S tests/ctest/input -B build-input-tests `
  -DLATENCY_SDL_INCLUDE_DIR=F:/gitclones/SDL3-3.4.10/include
```

16 项测试覆盖短脉冲、完整周期维持、连续击打之间的释放、双通道同时触发、暂停清理、有界溢出、多生产者顺序、清理时保留设备事件、工作线程退出、ASIO 合法 buffer、跨采样率音调/回调边界、驱动控制线程和 Windows 原始键盘线程生命周期。界面 XML、Visual Studio 工程 XML 与 `git diff --check` 也已检查通过。

ASIO 探针默认仅枚举；给出设备名才进行 48kHz、64/128 帧、每次 250ms 的静音回调测试：

```powershell
.\build-input-tests\Release\asio_probe.exe `
  F:\gitclones\portaudio-build-source\build-asio\Release\portaudio_x64.dll `
  "ASIO4ALL v2"
```

2026-12-01 本机测试：ASIO4ALL v2 报告双声道，允许 64–2048 帧、步进 8；不支持 64000Hz，支持 48000Hz/44100Hz。64 帧测试报告输出延迟 23.833ms、127 次回调、0 次欠载；128 帧报告 2.667ms、50 次回调、0 次欠载。这是短时驱动报告，不能当作物理延迟测量，亦不能推断运行游戏时不会爆音。该结果说明不能只按请求 buffer 数字判断延迟，建议本机先从 128 帧开始。

剩余游玩验收：使用已构建版本和真实鼓输入单侧高速连击、左右交替与双面同时击打；对照每通道客体高低变化和溢出日志。检查暂停、读档、切出窗口后无残留击打。再用硬件回环/高速摄像测量击打到声音和画面的延迟，记录声卡、ASIO4ALL 面板、安全缓冲、显示刷新率及渲染后端。

发布前用户已反馈本机构建“可以用”。使用 SDK 2.3.4 重建运行库后再次进行了相同静音测试：驱动当时报告 64000/48000/44100Hz 均支持；64 帧报告 1.333ms、173 次回调，128 帧报告 2.667ms、103 次回调，均为 0 次欠载。驱动配置已随游玩调整，两次报告不应当作单独 SDK 版本的性能对照。端到端物理延迟仍未测量。

ASIO is a trademark and software of Steinberg Media Technologies GmbH.
