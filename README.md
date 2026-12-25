# MyOS · 南京大学数字逻辑与计算机组成实验 12

在 **Nexys A7-100T** 上，用 USB 键盘写一个 C++ 程序，拨动开关输入数据，在 LED 上看到结果，再用 VGA 回放这段程序在五级流水线中的执行过程。板上的两颗 RISC-V 软核分别运行终端和音频工作台。笔记本通过网线提供文件、媒体解码、交叉编译和可选的英文 Codex 问答。

[版本与校验值](docs/versions.md) · [操作手册](docs/usage.md) · [完整演示](docs/demo.md) · [DDR2 使用指南](docs/ddr.md) · [音频工作台](docs/audio.md)

![MyOS 的内置动态桌面，来自 final.8 的 VGA 仿真](build/dusk.gif)

## 选一个位流

结档标签为 `lab12-archive`。两个位流都能离线进入终端。直接上板只需下载所选的一个文件，用网络功能则建议下载整个仓库，使用同版本的主机服务。

| 下载 | 对应版本 | 适合的场景 |
| --- | --- | --- |
| [lab12_ddr.bit](build/lab12_ddr.bit) | `lab12-ddr.3` | 最新桌面、键盘与板载方向键控制的 2048、高清图片、照片壁纸、可更换的角色动画 |
| [lab12_top.bit](build/lab12_top.bit) | `lab12-final.8` | 无需 DDR2 校准的兼容版。保留板载按键游戏、内置动画、音频与网络功能，媒体使用 160×120 缓冲 |

课程验收已结束。DDR2 最新位流通过 Vivado 时序检查，最后新增的动画缓存没有单独的实板验证记录。需要复现兼容版时请使用 [final.8 源码](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final.8)。下图均取自兼容版 VGA 仿真。

| 桌面角色动画 | 五级流水线 | 音频工作台 |
| --- | --- | --- |
| ![角色动画](build/reaction.gif) | ![指令追踪](build/trace.png) | ![多轨编辑](build/daw.png) |

## 第一次上板

1. 接好 PROG/UART、VGA 和 USB HOST 键盘。SW0、SW1、SW15 先置 0。SW0 用于复位，SW1 开启自动网络启动，SW15 控制音频输出。
2. 打开 Vivado Hardware Manager，依次选择 **Open Target → Auto Connect → Program Device**，加载位流。需要重启时将 SW0 拨到 1 再拨回 0。
3. 出现 `>` 后输入 `help`。试运行 `fib 12`，应看到 `144`。用 `keys` 查看快捷键，输入 `desktop` 进入桌面。

| 想体验的功能 | 从终端开始 |
| --- | --- |
| 编辑与回滚 | Shift + 方向键选中，Ctrl+C / X / V 复制、剪切、粘贴。Page Up 翻页，Ctrl+Shift+↑ 选取历史输出 |
| 桌面与文件管理 | `desktop` 后按 W 暂停动态背景，G 播放或停止角色动画，8 打开 Tile Garden。用 `files` 浏览主机共享区 |
| 板载外设 | `io watch` 后按 M，再拨动开关。也可以输入 `led 5a5a`、`seg deadbeef 81` |
| 性能与流水线 | `top` 查看性能，`bench fib` 跑基准，`trace demo` 查看示例。方向键逐周期移动，Esc 返回 |
| 音频 | 接音箱并打开 SW15，输入 `audio`。在 `audio>` 中输入 `play`、`synth` 或 `daw`。播放时 W 看波形，V 看峰值 |

## 接入笔记本

将开发板直连笔记本的专用有线网口。笔记本使用 `192.168.77.1/30`，开发板使用 `192.168.77.2`。普通文件和媒体功能可在局域网内使用，Codex 需要互联网和已登录的 CLI。

**主机端**需要 Node.js 22.2 或更高版本。媒体需要 FFmpeg，C++ 构建需要 WSL Ubuntu 和 RISC-V 裸机工具链。按需在仓库根目录运行以下命令。

```sh
node host/make_media.mjs
node host/build.mjs
node host/preflight.mjs
```

第一条生成测试图、动图和视频，第二条试编译示例，第三条检查环境。使用 Agent 时可另运行 `node host/preflight.mjs --agent`。

- **Windows 自动配置**　原本使用 DHCP 的专用网口可运行 [myos-start.cmd](myos-start.cmd)。结束时在服务窗口按 Ctrl+C，再运行 [myos-restore.cmd](myos-restore.cmd)，确认 DHCP 已恢复。
- **手动配置**　已有自定义静态地址时先记录原配置，按上面的直连地址配置网口，执行 `node host/lab12d.mjs`。结束后自行恢复原配置。

**板端**逐行执行，先确认 `net probe` 返回 `Host online`。查看图片和播放视频时按 Esc 返回。

```text
net connect
net probe
ls /media
view /media/test.png
play /media/demo.gif
play /media/clip.mp4
```

板端根目录对应仓库旁的 `../lab12-share/`。只使用可信直连网络，协议没有身份认证或加密。共享目录与个人文件不入库。演示文档中的校园照片、视频和原始角色 GIF 需自行放入 `media/`，也可以使用上面的测试素材。

### 用 DDR2 保存画面

输入 `ddr`，看到 `DDR2 ready` 后再操作。用 `wall /media/test.png` 设置照片壁纸，`wall off` 恢复动态背景。用 `play hd /media/clip.mp4` 体验 640×480 视频，普通 `play` 使用 320×240，实际帧率受百兆链路和解码速度影响。

将透明或白底短 GIF 放在 `../lab12-share/media/mascot.gif`。执行 `anim /media/mascot.gif`，加载完成后输入 `desktop` 并按 G。缓存支持 496 帧、256×240 像素，加载后可断网播放。`anim off` 或复位后恢复内置动画。

### 在板上跑程序，再看流水线

先试用内置示例。应用在笔记本编译，经网线下载后由板上 RV32I 主核执行。

```text
trace first
netboot demo
trace
```

程序返回后直接输入 `trace`，可以回放刚才的执行记录。`trace demo` 会改用演示样本。按 Esc 退出后，试试从创建到执行的完整流程。

```text
new sum
src sum
build sum
load sum
run sum
```

在编辑器里按 Ctrl+S 保存，再按 Esc 返回。程序使用 [io.h](apps/sdk/io.h) 读取拨码和按钮，控制 LED、数码管，用 `print_int` 等函数输出。只支持受限的裸机 C++17，没有键盘标准输入或标准库。程序应在约 5 秒内返回，输出在返回后显示。

可选的 [Agent 演示](docs/demo.md) 从 `cd /src` 开始。用英文 `ask` 创建或修改程序，查看改动清单后按 Y 写入或 N 放弃。Agent 可按需读取并向模型发送当前目录及子目录的文本，请把私密文件留在共享区外。应用正常返回后保留终端状态和问答上下文，可用 `ask +` 继续追问。

## 工程结构

| 路径 | 职责 |
| --- | --- |
| [board](board) · [引脚约束](lab12.xdc) | 两颗软核、VGA、以太网、板载外设及 DDR2 的顶层连接 |
| [rtl](rtl) · [firmware](firmware) | 25 MHz RV32I 五级流水线、终端固件、50 MHz RV32IM 音频核与音频固件 |
| [ddr](ddr) | MIG、AXI 视频 DMA、跨时钟约束。128 MiB DDR2 中低 4 MiB 用作媒体和壁纸双缓冲，余下空间预留给角色动画。CPU 指令与数据仍驻留片内存储 |
| [host](host) · [apps](apps) | Node.js 服务、FFmpeg 解码、文件与问答、编译器接口、示例和 SDK |
| [sim](sim) · [host/tests](host/tests) | RTL 测试平台、主机协议测试、固件回归 |
| [build](build) · [docs](docs) | 可下载的位流、画面预览、设计说明与各阶段记录 |

## 从源码构建

目标器件为 `xc7a100tcsg324-1`。仓库已有固件内存文件。修改固件后，在 Linux 或 WSL 中安装 GNU Make、Python 3 和支持 RV32I、RV32IM、ILP32 的 `riscv64-unknown-elf-` 工具链，运行 `make -B -C firmware`。

使用 Vivado 2020.2，安装 Digilent Nexys A7-100T 板卡定义。首次构建 DDR2 工程时，在仓库根目录运行以下命令。后续可直接运行第二条。

```sh
vivado -mode batch -source ddr/prepare.tcl
vivado -mode batch -source ddr/build.tcl
```

兼容版请在 `lab12-final.8` 标签下运行 `vivado -mode batch -source build_board.tcl`。两种构建分别写入 `build/lab12_ddr.bit` 与 `build/lab12_top.bit`。

<details>
<summary>常用回归命令</summary>

```sh
make -B -C host/tests check
make -B -C firmware/audio test
node host/tests/media_test.mjs
node host/tests/ddr_media_test.mjs
node host/tests/agent_test.mjs
vivado -mode batch -source run_simulation.tcl
vivado -mode batch -source run_cpu_test.tcl
vivado -mode batch -source run_audio_sim.tcl
```

DDR2 独立仿真与校准排障见 [DDR2 指南](docs/ddr.md)。历史测试数据对应各自的版本，不能替代新版本的实板验证。

</details>
