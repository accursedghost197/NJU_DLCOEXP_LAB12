# 实验十二 · RV32I 终端

在 Nexys A7-100T 上运行裸机命令行。实验十的五级流水 CPU 执行 C 程序，读取 PS/2 键盘缓冲区，并把命令和结果写入字符显存。VGA 使用 640×480 模式，顶部固定显示 `terminal`，其余 29 行用于滚动输出。青色提示符后有闪烁光标，结果和错误使用不同的颜色。

![仿真采集的 640×480 VGA 终端画面](build/terminal.png)

## 上板与操作

1. 将 VGA 显示器接到开发板，将键盘接到板上 USB HOST 口。编程线接到 PROG/UART 口。
2. 在 Vivado Hardware Manager 中连接开发板，选择 **Program Device**，加载 [终端位流](build/lab12_top.bit)。
3. 将 SW0 拨到 1 再拨回 0。LED0 亮后，等待屏幕出现 `> `。输入命令，按 Enter 执行。Backspace 可删除本次输入的字符并跨自动换行退回。每条命令最多容纳 127 个字符。Page Up 和 Page Down 每次翻动 29 行，最多可回看当前屏幕之前的 98 行。回看时光标隐藏，继续输入会返回当前命令行，并保留已输入的字符。复位会清空历史。

| 输入 | 显示 |
| --- | --- |
| `help` | 列出内建命令、参数及简要说明 |
| `hello` | `Hello World!` |
| `time` | `Uptime: N s`，N 为最近一次复位后的整秒数 |
| `fib 10` | `55`，按 F(0)=0、F(1)=1 迭代计算 |
| `fib 47` | `2971215073`，32 位无符号整数可表示的最后一项 |
| `fib 48` 或缺少参数 | `Usage: fib n (0..47)` |
| 其他命令 | `Unknown Command` |

## 工程与构建

打开 [Vivado 工程](lab12.xpr)。工程按相对路径引用 [实验十 CPU](../lab10/rtl/rv32ip.v)、实验十一的 [PS/2 接收器](../lab11/rtl/ps2_keyboard.v)、[键码译码器](../lab11/rtl/key_decode.v)、[VGA 时序](../lab11/rtl/vga_ctrl.v)和[字模 ROM](../lab11/rtl/font_rom.v)。移动工程时保留三个实验的相对位置。

指令和数据镜像随工程提供。修改 `firmware/` 下的源码后，在该目录用 GNU Make、Python 3 和 RISC-V 裸机 GCC 重新生成镜像。

```sh
make
# 使用 32 位前缀的工具链时
make CROSS=riscv32-unknown-elf-
```

本机 WSL 的交叉编译器位于课程目录的 `tmp/lab12-toolchain`。在 `firmware` 目录可运行 `make CROSS=../../../tmp/lab12-toolchain/usr/bin/riscv64-unknown-elf-`。

在实验十二目录下运行以下 Vivado 2020.2 批处理命令。系统仿真发送 PS/2 帧并检查真实固件的输出，记录整帧 VGA 像素。构建脚本在布线后检查建立和保持裕量，并将通过检查的位流写入 `build/lab12_top.bit`。

```sh
vivado -mode batch -source run_simulation.tcl
vivado -mode batch -source build_board.tcl
```

## 软硬件接口

板载 100 MHz 时钟四分频后经 BUFG 驱动 CPU、键盘、定时器和 VGA。CPU 在下降沿推进流水线，存储器和外设在上升沿采样总线。设计顶层为 [lab12_top.v](board/lab12_top.v)，软件入口为 [main.c](firmware/main.c)。

| CPU 字节地址 | 作用 |
| --- | --- |
| `0x00000000` | 16 KiB 指令 ROM，复位入口 |
| `0x00100000` | 16 KiB 数据 RAM，保存常量、全局变量和栈 |
| `0x00200000` | 32 KiB 字符显存。每行跨距 128 格，每格低字节为 ASCII，高字节为样式 |
| `0x00208000` | 可滚动正文的起始物理行，范围 0–126 |
| `0x00208004` | 位 15 打开显示，位 14 隐藏光标，位 13–7 和 6–0 指定光标物理行与列 |
| `0x00300000`、`0x00300004`、`0x00300008` | 查询输入缓冲区、读取队首字符、写入确认出队，各占一个 32 位寄存器 |
| `0x00400000` | 只读 32 位运行秒数，板上每 2500 万个系统时钟加一 |

[终端驱动](firmware/terminal.c)负责光标、显示属性、退格和滚屏。显存物理行 127 用于标题栏，滚屏时只清除回收的正文行。[系统测试](sim/lab12_top_test.v)覆盖真实按键帧、VGA 扫描输出、命令编辑、数值边界、滚屏和复位重启。
