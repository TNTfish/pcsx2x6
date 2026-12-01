# PCSX2x6 太鼓旧框适配版

为太鼓旧框专门适配的PCS2X2X6Fork, 加入了ASIO支持并修复吞音

面向《太鼓达人14》(等) 与 Windows 键盘鼓(例如TaikoCatz)，加入 ASIO 音频后端、短脉冲锁存与独立输入采集，减少快速连打漏触发和音画排队延迟。

- [下载 Windows x64 便携版](https://github.com/TNTfish/pcsx2x6/releases)
- [使用说明与已知限制](docs/TAIKO_LOW_LATENCY.md)
- 解压到新目录，运行 `pcsx2-qt.exe`；音频后端选择 **ASIO**，驱动选择 **ASIO4ALL v2**，建议从 **128 帧**开始。
- 需要自行安装 ASIO 驱动并配置合法取得的 BIOS、游戏与鼓键；发布包不包含这些个人文件。
- 自动更新已停用，后续版本请从本 fork 的 Releases 下载。

基于 [PS2Homebrew-arcade/pcsx2x6](https://github.com/PS2Homebrew-arcade/pcsx2x6)；保留 PCSX2、PCSX2x6 及第三方项目署名，模拟器源码按 GPL-3.0-or-later 发布。

ASIO is a trademark and software of Steinberg Media Technologies GmbH.

---

<p align="center">
  <a href="https://ps2homebrew-arcade.github.io/pcsx2x6/">
    <img src="./bin/resources/icons/AppIconLarge.png" alt="Logo" width="25%" height="auto">
  </a>
  <p align="center">
    A fork of PCSX2 to emulate NAMCO System246 and System256 arcade units
    
  <br />
  <img alt="GitHub Tag" src="https://img.shields.io/github/v/tag/Ps2homebrew-arcade/PCSX2x6?include_prereleases&sort=semver&style=for-the-badge&logo=GitHub&label=%20&color=black">
   <img alt="GitHub Downloads (all assets, all releases)" src="https://img.shields.io/github/downloads/Ps2homebrew-arcade/PCSX2x6/total?style=for-the-badge&logo=github&label=%20"> <a href="https://discord.gg/ghpjzNX7pH"><img alt="Discord" src="https://img.shields.io/discord/1481674266029064235?style=for-the-badge&logo=discord&label=%20">
   </a>
   
  
  </p>
  
</p>



## Get Started
> Please refer to [our website](https://ps2homebrew-arcade.github.io/pcsx2x6/) for that

## Special Thanks to:
- Tovarichtch, DiscoStarSlayer, Uyjulian, krHACKen, and many more for all your help
- Berion for the new app icon

