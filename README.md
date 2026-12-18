# NJU DLCOEXP Lab 12 · RV32I 终端

**首次使用请看 [Agent 版使用说明](docs/usage.md)**。终端 `ask` 固定使用 `gpt-6.3-astra` 轻度推理，自动衔接英文问答。Agent 能按需读取和直接修改 `pwd` 下的文本文件，建议先 `cd /notes` 再试用。请把敏感文件移出共享区。详见 [文件权限、上下文与协议](docs/m5.md)。

在 Nexys A7-100T 上运行的五级流水线 RISC-V 计算机。通过 USB 键盘输入命令，CPU 执行裸机 C 程序，结果显示在 VGA 屏幕上。仓库包含完整 RTL、字模、固件镜像、仿真模型和预编译位流。

[上板位流](build/lab12_top.bit) · [Vivado 工程](lab12.xpr) · [命令实现](firmware/main.c) · [系统测试](sim/lab12_top_test.v)

![640×480 VGA 输出仿真，展示 hello、time、fib 和 help](build/terminal.png)

当前扩展实现 [路线图](docs/network-roadmap.md) 的 M1、M2、[M3 虚拟文件系统](docs/m3.md)、[M4 图片、GIF 与视频播放](docs/m4.md)、[M5 Codex 英文问答](docs/m5.md) 和 [M6 C++ 网络引导](docs/m6.md)。终端可离线工作。使用网络时请按 [直连与实板验收](docs/m1-m2.md) 配置专用网口，并在笔记本使用 Node.js 22.2 或更新版本运行 `node host/lab12d.mjs`。共享根目录为工程旁边的 `../lab12-share/`。

播放媒体需要笔记本上的 FFmpeg。可先运行 `node host/make_media.mjs` 生成测试素材，再在板端用 `view media/test.png` 和 `play media/clip.mp4` 验收。`bars` 可离线测试 VGA。

使用问答前，在启动服务的终端运行 `node host/codex.mjs --check` 检查 CLI 路径、版本与登录状态。Windows 支持自动查找 Codex 桌面应用内置的 CLI。用 `node host/tests/ask_test.mjs` 做离线测试，追加 `--live` 可通过本机 UDP 回环提交一个固定的英文问题。仅在可信直连网口上启动服务。

网络引导使用 [C++ SDK](apps/sdk/) 和笔记本上的 RV32I 裸机工具链。Windows 主机使用 WSL 的 Ubuntu。先运行 `node host/build.mjs` 检查交叉编译器，再按 [M6 演示步骤](docs/m6.md) 启动服务。板端执行 `build demo` 和 `load demo`，确认 CRC 通过后，即可拔掉网线并执行 `run demo`。

## 快速上板

1. 将显示器接到 VGA 口，键盘接到 USB HOST 口，编程线接到 PROG/UART 口。
2. 在 Vivado Hardware Manager 中依次选择 **Open Target → Auto Connect → Program Device**，加载 [lab12_top.bit](build/lab12_top.bit)。
3. 保持 SW1 为 0，将 SW0 拨到 1 再拨回 0。LED0 亮起后，等待屏幕出现 `> `，输入 `help` 并按 Enter。

| 命令 | 结果 |
| --- | --- |
| `help` | 列出命令、参数和说明 |
| `hello` | 输出 `Hello World!` |
| `time` | 显示从最近一次复位起经过的整秒数 |
| `fib 10` | 输出 `55`。采用 F(0) = 0 和 F(1) = 1，参数范围为 0–47 |
| `fib 48` | 提示 `Usage: fib n (0..47)` |
| `keys` | 查看编辑、选择、复制与翻页快捷键 |
| `net status`、`net connect`、`net probe` | 查看链路和计数器、重新握手、查询主机服务 |
| `net echo hello`、`net test 1000`、`net cancel` | 回显文本、批量测量、取消任务 |
| `pwd`、`ls [path]`、`cd [path]` | 查看当前目录、列目录、切换目录 |
| `mkdir notes/demo`、`cat notes/demo.txt` | 新建目录、分页查看文本 |
| `edit notes/demo.txt` | 打开或新建 2 KiB 以内的 ASCII 文件，Ctrl+S 保存，Esc 退出 |
| `bars`、`view media/test.png` | 查看本地彩条或共享目录中的图片 |
| `play media/demo.gif`、`play 20 media/clip.mp4` | 播放 GIF 或短视频，空格暂停与继续，Esc 或 Ctrl+C 退出 |
| `net stats` | 查看网络计数、换帧次数、丢帧数和平均帧率 |
| `ask Why is fib 12 equal to 144?` | 向 Codex 提问，等待期间可运行本地命令。空格翻页，Ctrl+C 取消 |
| `ask Save that explanation to fib.txt` | 根据上文在当前目录写入文件。用 `cat fib.txt` 检查结果 |
| `ask /new` | 清空问答上下文和待保存回答，保留磁盘文件 |
| `askfile src/demo.cpp` | 查看文件路径与字节数，按 Y 提交该文件让 Codex 用英文解释，按 N 取消 |
| `asksave fib.txt` | 将最近一次回答新建保存到 `/notes/fib.txt`，不覆盖已有文件 |
| `build demo` | 在笔记本交叉编译共享目录的 `src/demo.cpp` |
| `load demo`、`run demo` | 分段下载、读回校验，随后在板上离线运行 |
| `netboot demo` | 使用已构建镜像或首次编译后直接加载运行。SW1 为 1 时板级复位自动尝试一次 |
| 未知命令 | 输出 `Unknown Command` |

每条命令最多 127 个字符。Backspace 可跨自动换行删除本次输入。Page Up 和 Page Down 每次翻动最多 29 行，屏幕之前还能保留 98 行历史。回看时光标隐藏，继续输入会返回原命令行。复位会清空历史。

使用方向键、Home、End、Delete 和 Ctrl+方向键编辑。按住 Shift 移动即可选择。Ctrl+A/C/X/V 对应全选、复制、剪切和粘贴。无选区时 Ctrl+C 取消任务或清空输入。Ctrl+Shift+↑ 进入输出浏览模式，Shift+方向键选择历史文本，Ctrl+C 复制，Esc 返回草稿。

## 工程结构

| 路径 | 职责 |
| --- | --- |
| [board](board/) · [lab12.xdc](lab12.xdc) | 板级顶层、时钟、复位和引脚约束 |
| [rtl/cpu](rtl/cpu/) | RV32I 五级流水线、寄存器堆、前转和暂停 |
| [rtl/soc](rtl/soc/) | 指令 ROM、数据 RAM、应用加载器、看门狗、地址译码、计时器 |
| [rtl/keyboard](rtl/keyboard/) | PS/2 帧接收、扫描码译码、16 位事件队列 |
| [rtl/vga](rtl/vga/) | 字符显存、字模、光标、VGA 扫描时序和媒体双缓冲 |
| [rtl/net](rtl/net/) | PHY 管理、RMII MAC、双时钟收发缓冲和媒体分片重组 |
| [host](host/) | 笔记本 UDP 服务、FFmpeg 解码、Codex 问答、交叉编译服务和主机测试 |
| [apps](apps/) | 单文件 C++ 示例、启动汇编、链接脚本和输出接口 |
| [firmware](firmware/) | 启动汇编、链接脚本、终端驱动、命令解析和初始化镜像 |
| [sim](sim/) | PS/2 键盘、RMII 对端模型和系统级自检 |
| [build](build/) | 可直接上板的位流与 VGA 仿真截图 |

## 从源码运行

目标器件为 `xc7a100tcsg324-1`，使用 Vivado 2020.2。可直接打开 `lab12.xpr`，也可在已配置 Vivado 的终端中从仓库根目录运行以下命令。

```sh
vivado -mode batch -source run_simulation.tcl
vivado -mode batch -source build_board.tcl
```

两个脚本均调用 [create_project.tcl](create_project.tcl) 加载源文件。工程文件缺失时会自动创建。仿真通过时打印 `PASS lab12_top_test`，布线、位流生成和时序检查通过后打印 `LAB12_BITSTREAM_PASS`，生成 `build/lab12_top.bit`。

### 修改固件

工程自带 [指令镜像](firmware/program.mem) 和 [数据镜像](firmware/data.mem)。修改 C 或汇编后，在 Linux 或 WSL 下使用 GNU Make、Python 3 和 RISC-V 裸机 GCC 重新生成两份镜像，再运行上述仿真与构建命令。

```sh
make -C firmware
```

默认工具前缀为 `riscv64-unknown-elf-`，编译目标为 RV32I / ILP32。使用另一种工具前缀时可运行 `make -C firmware CROSS=riscv32-unknown-elf-`。

## 软硬件接口

100 MHz 板载时钟四分频后经 BUFG 驱动 25 MHz 的 CPU 和 VGA，二分频后驱动 50 MHz 的 RMII 收发逻辑。CPU 在下降沿推进流水线，存储器和外设在上升沿采样。按键事件进入 FIFO 后，软件依次查询、读取、确认出队，再把字符和颜色属性写入显存。

| 字节地址 | 用途 |
| --- | --- |
| `0x00000000` | 32 KiB 指令 ROM，复位入口 |
| `0x00010000` | 32 KiB 应用取指区，固定入口 |
| `0x00100000` | 16 KiB 数据 RAM，存放常量、变量和栈 |
| `0x00110000` | 32 KiB 应用数据 RAM，至少保留 4 KiB 栈 |
| `0x00200000` | 32 KiB 字符显存，每格 16 位，低字节为 ASCII，高字节为显示样式 |
| `0x00208000` | 当前显示的第一行，范围为 0–126 |
| `0x00208004` | 位 15 使能显示，位 14 隐藏光标，位 13–7 和 6–0 指定物理行与列 |
| `0x00300000`、`0x00300004`、`0x00300008` | 键盘就绪、队首数据和出队确认 |
| `0x0030000C` | 键盘事件丢弃计数 |
| `0x00400000`、`0x00400004` | 32 位运行秒数和毫秒数 |
| `0x00500000` | 网络状态与收发控制，详见 [寄存器表](docs/m1-m2.md) |
| `0x00500024`–`0x00500038` | [媒体控制、收片位图和换帧统计](docs/m4.md) |
| `0x00501000`、`0x00502000`、`0x00503000` | 控制接收、发送、媒体接收，各 2 KiB |
| `0x00600000`、`0x00601000`、`0x00610000` | [应用控制、输出缓存和指令加载窗口](docs/m6.md) |

显存每行跨距为 128 格。物理行 0–126 构成环形缓冲区，物理行 127 保存标题。VGA 每次显示 29 行正文，回看时只移动显示起点。具体实现见 [终端驱动](firmware/terminal.c) 和 [VGA 显存控制器](rtl/vga/vga_mmio.v)。

## 验证范围

详见 [M6 网络引导验证](docs/m6.md)、[M5 问答与授权流程](docs/m5.md)、[M4 测试记录及实板步骤](docs/m4.md)、[M3 文件系统操作和测试](docs/m3.md) 与 [M1/M2 网络验收记录](docs/m1-m2.md)。

系统测试通过 PS/2 输入帧执行命令，检查显存内容和整帧 VGA 像素顺序，覆盖退格、连续命令、参数边界、历史覆盖、翻页后恢复输入、复位、选区剪贴与网络收发。仿真缩短了计时周期，实板每 2500 万个时钟计一秒。
