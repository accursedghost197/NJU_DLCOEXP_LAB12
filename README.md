# MyOS · NJU DLCOEXP Lab 12 双核 FPGA 终端与音频工作台

**Nexys A7-100T** 上的一套双核系统。25 MHz RV32I 主核运行终端、图形桌面和网络应用，50 MHz RV32IM 音频核负责实时合成。接入 USB 键盘和 VGA 显示器即可离线使用。用一根网线直连笔记本后，终端还可以读写本地文件、播放媒体、调用 Codex，以及下载并执行 C++ 程序。

**DDR2 显示分支**　[DDR2 版位流](build/lab12_ddr.bit) 配合本分支主机服务使用。输入 `ddr` 查看校准结果。联网执行 `anim /media/mascot.gif`，等加载完成再进入 `desktop`，按 G 播放 DDR2 高清动画。`anim off` 恢复内置动画。校准后，`wall /media/campus.jpg` 可为桌面设置全分辨率照片，`view` 使用 640×480，`play` 使用 320×240，`play hd` 使用 640×480。所有新模式用 RGB444。[演示步骤、构建与限制](docs/ddr.md) 说明了校准和回退方法。下文的 `lab12_top.bit` 与 final.8 资源数据对应保留的离线兼容版。

**MyOS 开机动画**　SW1 置 0，加载位流或释放 SW0 后，声波标志、星光与进度条会播放约 1.88 秒。输入第一个字符即可直接开始使用终端。SW1 自动网络启动时略过动画。

![开机动画中的链路状态与进度条](build/boot.gif)

预览由 XSim 每四帧采集一次，测试在中途将模拟链路从 IDLE 切到 LINK。实板按实际连接状态显示。

**Tile Garden**　输入 `desktop`，按 8 进入 4×4 数字合并游戏。新版 DDR2 位流支持方向键、WASD 和板上四个方向按钮，目标 2048。R 重开，Esc 回桌面。[游戏画面](build/garden.png)

**离线音频工作台**　只需加载 [lab12_top.bit](build/lab12_top.bit)。终端输入 `audio` 或桌面按 7 / A，接音箱，SW15 拨到 1。在 `audio>` 输入 `play` 播放内置曲目、`synth` 调音色、`daw` 编排 12 轨循环。播放中按 W 看波形，V 看最近 32 段的峰值。LED 跟随音量，数码管显示分秒。退出后回到原界面。SW1 仍控制网络启动。[快速演示](docs/usage.md#离线音频工作台) · [整合设计](docs/audio.md)

| V · 振幅峰值 | W · 实时波形 |
| --- | --- |
| ![播放器峰值](build/audio.png) | ![播放器波形](build/wave.png) |

**M13 图形桌面与文件管理器**　键入 `desktop`，可以看到晚霞、流云、星光和湖面倒影。按 G 播放右下角的角色表情，再按停止。W 单独控制壁纸动画。按方向键选应用，Enter 启动，Esc 返回。用 `files /notes` 直接打开共享文件夹，可以编辑、复制、移动、改名和确认删除。图形桌面离线可用，浏览文件需本版主机服务。[桌面操作与演示](docs/m13.md)

![桌面 G 键表情的 VGA 仿真预览](build/reaction.gif)

**M12 流水线回放**　桌面按 4 优先查看最近的应用记录，空记录时自动演示。也可以直接输入 `trace demo`，按右键观察载入结果如何转发，再按 N 跳到分支冲刷。运行自己的 C++ 程序后输入 `trace` 可回看 256 个周期。[读图与演示](docs/m12.md)

![流水线回放](build/trace.png)

**M10 板载外设**　输入 `io watch`，在键盘上按 M，再拨动 SW2–SW15。VGA、LED 与数码管会同步变化。接入主机后用 `netboot panel` 运行 C++ 外设示例。[外设接口与验收](docs/m10.md)

**M9 自定义 C++**　用 `new greet` 创建模板，`src greet` 编辑，`netboot greet` 编译并在 FPGA 上执行。`apps` 显示可用程序。[查看示例和边界](docs/m9.md)

**M8 流水线实验**　先试 `bench pipe`。两段程序各执行 106 条指令，调整顺序后，载入停顿从 32 次降到 0，周期从 142 降到 110。输入 `top` 查看实时计数器，连上主机后按 T 发起网络测试。[查看测量方式和完整数据](docs/m8.md)

**M7 终端升级**　用 Tab 补全命令和共享路径，`help calc` 查看单条用法，`theme amber` 切换配色。

请配套使用本版位流与主机服务。Agent 写入前列出改动，按 Y 保存、N 放弃。提问失败或取消后，`asksave` 显示 `No answer`。`netboot` 会检查目标源码，内容变更时自动重编译。

**[现场演示流程](docs/demo.md)** · **[操作与验收手册](docs/usage.md)** · [上板位流](build/lab12_top.bit) · [Vivado 工程](lab12.xpr) · [主机服务](host/lab12d.mjs)

![XSim 采集的 640×480 VGA 帧，显示 hello、time、fib 10 和分组 help](build/terminal.png)

## 从哪里开始

**验收交付版 `lab12-final.8`**　`run` 和 `netboot` 完成后保留工作目录、命令历史、剪贴板、回滚和在线 Agent 会话。新版主机服务会向 Agent 提供板端 SDK，先交叉编译检查再交给用户确认。见[连续开发演示](docs/usage.md#6-c-下载与拔线运行)。需要从仓库准备演示环境时，先在根目录运行 `node host/make_media.mjs` 和 `node host/build.mjs` 生成测试媒体并试编译四个 C++ 示例。共享文件位于仓库旁的 `lab12-share`，请勿将个人文件提交到仓库。

| 目标 | 准备 | 第一次验证 |
| --- | --- | --- |
| 离线终端 | 接 VGA、USB HOST 键盘、PROG/UART 编程线 | 加载位流，执行 `fib 12`，应显示 `144` |
| 板载外设 | 无需主机，SW0、SW1 保持 0 | `led 5a5a`、`seg deadbeef 81`、`io watch` |
| 图形桌面 | USB HOST 键盘 | `desktop` → G 播放表情 → W 暂停背景 → W 继续 → 4 看流水线 → Esc → 5 看外设 → Esc → T 回终端 |
| 文件管理器 | 直连主机并启动本版服务 | `files /notes`，N 新建文本，Ctrl+S 保存，Esc 回到列表 |
| 流水线回放 | 无需主机 | `trace demo`，方向键单周期，N / P 定位事件，空格播放，Esc 返回 |
| 性能实验 | 无需主机 | `bench` 检查七行 PASS，再用 `top` 和空格冻结数值 |
| 直连与文件共享 | 专用有线网口、Node.js 22.2+，无 npm 依赖 | `net probe` 显示 `Host online`，`ls /` 列出共享目录 |
| 图片、GIF、视频 | 笔记本安装 FFmpeg，生成[测试素材](host/make_media.mjs) | `view /media/test.png`，按 Esc 返回 |
| 英文文件 Agent | 笔记本联网、Codex CLI 已登录，可用 `gpt-6.3-astra` 的 `low` 档 | `cd /notes` 后用 `ask List the files here`，与 `ls` 核对 |
| C++ 网络引导 | 笔记本有 RV32I 裸机工具链，Windows 使用 WSL 的 Ubuntu | `build demo` → `load demo` → 拔线 → `run demo` |

### 三步启动

[验收前检查与剩余风险](docs/acceptance.md) · 启动主机服务前在工程根目录运行 `node host/preflight.mjs --agent`。只演示离线功能可直接加载位流。

1. **上板**　SW1 置 0。用 Vivado Hardware Manager 的 Open Target → Auto Connect → Program Device 加载 [lab12_top.bit](build/lab12_top.bit)。SW0 拨到 1 再回 0，LED0 亮后等待 `>`，键入 `help`。
2. **可选直连**　Windows 上使用 DHCP 的有线网口可在直连后双击 [myos-start.cmd](myos-start.cmd)，按提示输入 `YES`，演示后按 Ctrl+C 并双击 [myos-restore.cmd](myos-restore.cmd) 恢复自动获取地址。手动方式为将笔记本专用以太网口设为 `192.168.77.1/30`，开发板固定为 `192.168.77.2`。在仓库根目录运行 `node host/lab12d.mjs`，保持窗口打开。仅 Codex 需要访问互联网。详见[准备与接线](docs/usage.md#2-笔记本与网线)。
3. **板端确认**　依次执行 `net status`、`net connect`、`net probe`。看到 `Host online` 后再测文件、媒体和编译。Agent 另等主机打印 `[ask] ready gpt-6.3-astra low`。

> **共享范围**　板端 `/` 映射到仓库同级的 `../lab12-share/`，内有 `notes/`、`media/`、`src/`。仅用可信直连网口，协议没有身份认证或加密。普通 `ask` 可以按需将当前目录及子目录的文本提交给模型。Y/N 确认只控制写入。演示时先进入独立练习目录，私密文件留在共享区外。

## 软硬件分工

| 模块 | 开发板 | 笔记本 | 详细说明 |
| --- | --- | --- | --- |
| M1 终端 | PS/2 事件、编辑、剪贴板、回滚、VGA 扫描 | 无需主机 | [键盘与终端](docs/m1-m2.md) |
| M2 网络 | RMII、ARP、IPv4、UDP、握手与重试 | 单板会话、去重、回复缓存 | [直连与测试](docs/m1-m2.md) |
| M3 文件 | 路径、分页、全屏编辑 | 路径检查、版本校验、保存 | [文件系统](docs/m3.md) |
| M4 媒体 | 校验分片，双缓冲换帧，放大至 640×480 | FFmpeg 解码并发送 160×120 RGB332 帧 | [媒体协议](docs/m4.md) |
| M5 Agent | 发送当前目录和问题，分段显示英文回答 | 预热 CLI、维护对话、按需调用目录工具 | [权限与问答](docs/m5.md) |
| M6 网络引导 | 下载镜像、读回验证 CRC、执行、看门狗恢复 | 交叉编译 C++17、生成并缓存镜像 | [应用与引导](docs/m6.md) |
| M7 终端扩展 | 补全、历史、主题、计算器、撤销重做 | 文件操作、目录候选、时间查询 | [命令与验收](docs/m7.md) |
| M8 硬件性能 | 双快照、基准对照、实时面板 | T 键测试时应答 UDP 回显 | [实验与计数口径](docs/m8.md) |
| M9 自定义程序 | 创建、编辑、补全与运行目标 | 发现共享源码、交叉编译、缓存 | [从空白到执行](docs/m9.md) |
| M10 板载外设 | 同步、消抖、按键记录、数码管扫描、寄存器权限 | 可选编译 panel 和自定义程序 | [外设与 SDK](docs/m10.md) |
| M12 流水线回放 | 真实五级 PC、旁路、停顿、冲刷与访存写回，256 周期环形采样 | 无 | [追踪器](docs/m12.md) |
| 音频 | RV32IM、22,050 Hz 采样、8 位 PWM、播放器、音色库和 12 轨 DAW | 无需主机 | [音频架构](docs/audio.md) |
| M13 图形桌面 | 图块、透明角色图层、应用切换、文件窗口、快捷键和对话框 | 目录分页、文件事务、媒体解码 | [桌面与文件](docs/m13.md) |

### 工程导航

- [board/](board/) 和 [lab12.xdc](lab12.xdc) 连接时钟、复位、键盘、VGA、网口与引脚。
- [rtl/cpu/](rtl/cpu/) 和 [rtl/soc/](rtl/soc/) 实现处理器、存储器、计时器与应用加载器。[keyboard](rtl/keyboard/)、[vga](rtl/vga/) 和 [net](rtl/net/) 实现外设。
- [firmware/main.c](firmware/main.c) 是命令入口。[firmware/](firmware/) 包含裸机驱动与随工程提交的 `program.mem`、`data.mem`。独立音频核位于 [rtl/audio](rtl/audio/)，[音频固件](firmware/audio/) 生成 `audio_program.mem` 和 `audio_data.mem`。
- [host/](host/) 包含笔记本端 Node.js 服务与测试。[apps/](apps/) 提供四个默认程序和 [SDK](apps/sdk/)。实际编译读取共享区的 `/src/目标名.cpp`，缺少文件时才从示例补齐。
- [sim/](sim/) 提供键盘、以太网对端和整机自检。[build/](build/) 存放位流与仿真截图。[阶段路线图](docs/network-roadmap.md) 保留设计过程。

<details>
<summary>时钟、显存和 CPU 地址表</summary>

板载 100 MHz 时钟分频得到主核与 VGA 的 25 MHz 和音频核与 RMII 的 50 MHz。两颗 CPU 在下降沿推进流水线，存储器和外设在上升沿采样。终端每行显示 68 个正文字符，桌面使用全部 70 列。显存每行跨距 128 格，物理行 0–126 用于正文和回滚，第 127 行保存标题。

| 字节地址 | 用途 |
| --- | --- |
| `0x00000000`、`0x00010000` | 终端指令 ROM 64 KiB、应用指令 RAM 32 KiB |
| `0x00100000`、`0x00110000` | 终端数据 RAM 64 KiB、应用数据 RAM 32 KiB |
| `0x00200000` | 字符显存 32 KiB，每格 16 位，低字节字符，高字节样式 |
| `0x00208000`、`0x00208004`、`0x00208008` | 显示起始行、显示使能与光标位置、主题 |
| `0x00300000`–`0x0030000C` | 键盘就绪、读取、出队、丢弃计数 |
| `0x00400000`、`0x00400004` | 运行秒数、毫秒数 |
| `0x00400100`、`0x00400120` | CPU 性能快照 A、B，每组 8 个 32 位计数 |
| `0x00500000`、`0x00500024`–`0x00500040` | 网络控制、媒体状态、收发字节计数 |
| `0x00501000`、`0x00502000`、`0x00503000` | 控制接收、发送、媒体接收缓冲区，各 2 KiB |
| `0x00600000`、`0x00601000`、`0x00610000` | 应用控制、输出缓存、指令加载窗口 |
| `0x00700000`–`0x00700018` | 拨码、按键、LED、显示值、位选与小数点、按下记录、毫秒数 |
| `0x00800000`、`0x00802000` | 追踪控制与计数、8 KiB 采样窗口 |

</details>

## 构建与回归

目标器件为 `xc7a100tcsg324-1`，已使用 Vivado 2020.2 验证。直接上板可使用现成位流。修改固件后，先在 Linux 或 WSL 中用 GNU Make、Python 3 和 RISC-V 裸机 GCC 更新镜像。仅修改主机服务时，重启该服务并在板端重新握手即可。

```sh
make -B -C host/tests check
make -B -C firmware/audio test
make -B -C firmware
```

固件默认使用 `riscv64-unknown-elf-` 前缀，工具链需在 PATH 中，支持 RV32I、RV32IM 和 ILP32，并提供 RV32I 的 libgcc。使用其他前缀时可指定 `CROSS=riscv32-unknown-elf-`。在已配置 Vivado 的终端从仓库根目录执行以下命令。

```sh
vivado -mode batch -source run_simulation.tcl
vivado -mode batch -source run_cpu_test.tcl
vivado -mode batch -source run_audio_sim.tcl
vivado -mode batch -source build_board.tcl
```

整机和音频仿真的通过标志分别为 `PASS lab12_top_test`、`RV32IM_PASS`、`PASS visual_test` 和 `PASS audio_top_test`。构建完成时应出现 `LAB12_BITSTREAM_PASS`，并更新 `build/lab12_top.bit`。只改应用 C++ 源码时，在板端重新 `build` 和 `load` 即可。

<details>
<summary>笔记本端回归命令</summary>

在仓库根目录逐项运行。测试使用临时共享目录和本机回环地址，按顺序占用 UDP 4012、4013。默认不向在线模型提问。最后三项中前两项需要交叉工具链，最后一项需要 FFmpeg。

```powershell
node host/tests/preflight_test.mjs
node host/tests/recovery_test.mjs
node host/tests/fake_board.mjs
node host/tests/files_test.mjs
node host/tests/ask_test.mjs
node host/tests/ask_server_test.mjs
node host/tests/agent_test.mjs
node host/tests/ask_cpp_test.mjs
node host/tests/build_test.mjs
node host/tests/media_test.mjs --minute
```

可选的 `node host/tests/ask_test.mjs --live` 和 `node host/tests/agent_test.mjs --live` 会使用当前登录账号的额度，分别测试真实英文回答和两轮文件操作。

</details>

## 验证范围

**M12 / M13 复查**　`trace first` 从 `0x10000` 开始，桌面 Trace 入口保留已有采样。文件管理器向上跨页选中相邻文件，切换目录从首项开始，编辑和播放失败时显示原因。双核整合以 `lab12-m13.1` 为基础，保留主核的追踪窗口、桌面角色与文件管理功能。

`lab12-final.8` 已重新生成位流。XSim 检查动态壁纸、角色叠加、G 键播放与自动恢复、W 键、游戏切换与音频画面隔离。此前 `lab12-final.5` 的回归记录如下。XSim 检查程序返回后的回滚、命令历史、剪贴板、目录和连续 ASK 报文。UDP 回环测试使用模拟 Agent 和真实交叉编译器，验证编译、加载后可追问，以及重新握手会清除旧记录。下表保留 `lab12-final.3` 的整机回归记录，资源与时序已对照新版报告。`lab12-final.4` 另通过了 Windows 网卡脚本模拟测试，实际切换与恢复需在直连时验证。[动画、可视化与显存压缩](docs/visuals.md) 记录本次硬件变化。[整合版审查与修复记录](docs/final-review.md) 包含界面变化、性能对比与实板复测步骤。推荐使用同一提交中的位流与服务。可在 PowerShell 执行 `Get-FileHash build/lab12_top.bit` 核对 SHA-256。

```text
0F09B5335FA6F95DED8A0EC30F8FE63A294EF041920A8FFFE35995A064E9F6C6
```

| 项目 | 双核整合版结果 |
| --- | --- |
| 固件与主机 | 10 组终端 C 测试、6 组音频 C 测试及 9 组 Node.js 测试通过，含文件冲突、删除确认、计数回绕及真实交叉编译 |
| 本机回环 | 1,000 次回显全部收到，重试 0 次。60 秒视频在模拟换帧时钟下显示 1,200 帧 |
| 外设与隔离 | 81 个引脚及电压标准与课程约束表一致。独立仿真检查 7 个可读端口、4 个可写端口和 16 种拒绝访问，含音频通信端口 |
| 显示仿真 | 开机进度、跳过和自动结束，5,495 个显存字地址互不重叠，V/W 切换、LED 衰减与数码管分秒显示 |
| 音频仿真 | RV32M 乘除、PWM 节拍与占空比、PS/2、音色库、复位、DAW、双入口和退出静音。[测试条件与周期限制](docs/audio.md) |
| 整机仿真 | XSim 覆盖角色像素与透明边界、图形桌面、目录请求、编辑器与终端切换、流水线采样、停顿、转发、冲刷、回放、无效取指标识、首尾窗口保留、面板与外设引脚、C++ 外设程序、自定义 C++ 入口、全部七个基准、面板刷新与恢复、补全、计算器、主题、键盘、VGA、网络、媒体、问答、应用启动和故障恢复 |
| 布局布线 | 15,532 LUT、6,023 寄存器、123/135 BRAM、4 DSP。建立余量 +0.479 ns，保持余量 +0.012 ns |
| 时序检查 | 内部未约束端点 0，跨时钟域报告中 Unsafe 与 Unknown 均为 0 |
| 现场待验 | 实际音量、长曲节拍、12 轨密集演奏与编辑时的音质、实板桌面、图形文件操作、回放、开关、按键、LED 与数码管，`bench pipe` 与 `top`，物理链路、实际帧率与往返时间、键盘和显示器兼容性、板端 Agent 读写、拔线执行 |

[按手册逐项验收并记录实板数据](docs/usage.md)
