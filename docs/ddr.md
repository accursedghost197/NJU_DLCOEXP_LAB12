# MyOS · DDR2 显示与上板检查

新版桌面角色以 256×256 原生像素显示，卡片底色加深。输入 `desktop` 后按 8 进入 2048，方向键、WASD 和板载方向按钮均可移动。R 重开，Esc 返回。

## 快速演示

1. 在 Nexys A7-100T 上加载 [lab12_ddr.bit](../build/lab12_ddr.bit)。保留的 [lab12_top.bit](../build/lab12_top.bit) 是 final.8 兼容版。把 SW0、SW1 置 0，连接 USB 键盘与 VGA。切换不同位流后重新连接网络会话。
2. 启动与本版匹配的 `lab12d`。如果旧服务仍在运行，先处理完未保存的问答和文件改动，再重启。沿用[原有直连网卡与恢复流程](usage.md)。服务启动后，先在板端执行下列命令。

```text
ddr
net connect
net probe
wall /media/campus.jpg
desktop
```

等待 `DDR2 ready`、`Host online` 和 `Wallpaper set. Open desktop`，再进行对应的下一步。在桌面检查照片、半透明卡片和高亮边缘，移动焦点，按 G 播放表情，按 Esc 返回。壁纸下载后可断网显示，复位或重新加载位流会清空。W 只控制内置动态背景。

3. 以下每条媒体命令结束或按 Esc 退出后再输入下一条。播放时空格暂停或继续。在文件管理器打开媒体也会自动采用对应的默认清晰度。

```text
view /media/nju.png
play /media/nju.gif
play /media/nju.mp4
play hd /media/nju.mp4
net stats
desktop
```

再次进入桌面，检查照片是否保留。Esc 回终端，运行 `wall off` 和 `desktop` 恢复动态壁纸。示例文件位于本地 Delivery 的 `lab12-share/media`。从仓库单独部署时可以换成自己的图片、GIF 和视频。主机仍通过 FFmpeg 解码，板端接收的是像素。

## 显示规格

| 模式 | 主机输出 | 每帧传输 | 板上输出 |
|---|---|---|---|
| view、wall | 640×480 RGB444 | 480 包，600 KiB | 每个像素直接显示 |
| play、play 10/20/30 | 320×240 RGB444 | 120 包，150 KiB | 每点放大 2×2 |
| play hd | 640×480 RGB444 | 480 包，600 KiB | 原生像素，视频默认抽样 10 fps |
| 未校准时的 view、play | 160×120 RGB332 | 16 包，18.75 KiB | 每点放大 4×4 |

VGA 保持 640×480，25 MHz 像素时钟，约 59.52 Hz。主机保持媒体比例并补黑边。GIF 遵循源时间戳。100 Mbps 直连、单包接收槽、主机调度、重传和垂直消隐都限制实际帧率。高清模式每包至少间隔约 0.225 ms，480 包约需 108 ms，未计解码、请求和等待换帧。优先流畅时使用普通 `play`。帧率参数用于抽样，实际显示帧率用 `net stats` 观察。不要将兼容版的 20 fps 验收目标直接套用到高清模式。

## 故障检查

- `DDR2 unavailable` 表示控制器尚未完成校准。稍等后重试，仍未就绪时检查位流和板型，再用 SW0 复位一次。此时 `view`、`play` 使用片内缓冲，`wall` 提示未就绪。
- `DDR2 fault` 表示写缓冲忙、读行未及时完成或 AXI 接口报错。按 Esc，再执行 `ddr`。若未恢复，复位后重试。必要时加载兼容版位流。
- `BAD FPS` 或 `BAD READY` 先检查电脑是否仍在用旧版主机服务。频繁丢帧时检查 100 Mbps 全双工直连与防火墙，改用 `play 10`。VGA 锁定、DDR2 实际校准和持续网线吞吐需要在实板复测。

## 设计

[video_dma.v](../ddr/video_dma.v) 通过 MIG 的 128 位 AXI4 接口访问 DDR2。低 4 MiB 分为四个 1 MiB 区域。媒体和桌面各两页。每个分片在页内占一个 2048 字节槽，实际使用 1280 字节，对应完整一行或缩小图的相邻两行。每像素按低字节在前存放 0x0RGB。突发读写不跨 4 KiB 边界。

[frame_rx.v](../rtl/net/frame_rx.v) 检查会话、帧号、大小和分片编号，记录最多 480 位接收情况。只有所有分片齐全、写响应结束且未报错的页面才能在垂直消隐期切换。两个行缓冲交替使用，显示当前行时预取下一行。照片独立保存在壁纸页，切入媒体不会覆盖。两个时钟域通过请求和完成标志交接，数据走双口 RAM。

[host/media.mjs](../host/media.mjs) 保留旧版 16 分片格式。START 首字节高两位分别使用 0x40 和 0x80 选择缩放或原生分辨率。首个 READY 仍以 0xffff 请求整帧。补包时在令牌与帧号之后发送 4 或 15 个大端 32 位缺失位图，每个字的最低位对应该组首个分片。主机重发当前帧，不重新解码。

## 构建与测试

使用已安装 Digilent Nexys A7-100T 板卡定义的 Vivado 2020.2，在仓库根目录按顺序运行。首次生成控制器或需要重建独立工程时运行第一行。第二行使用已生成的控制器与本仓库的固件内存文件。

```powershell
vivado -mode batch -source ddr/prepare.tcl
vivado -mode batch -source ddr/build.tcl
node host/tests/ddr_media_test.mjs
node host/tests/media_test.mjs
```

`lab12.ddr/lab12.xpr` 是 DDR2 版本工程。原有 `build_board.tcl` 仍用于无 DDR2 的版本。重新编译固件后也要重新构建相应位流。运行以下 XSim 测试可验证接口，在独立目录中运行可将模拟器中间文件与源码分开。

```powershell
xvlog rtl/net/frame_rx.v ddr/video_dma.v ddr/ddr_test.v
xelab work.ddr_test -s ddr_test
xsim ddr_test -runall
```

测试使用带周期性停顿的 AXI 从机模型，覆盖乱序包、重复包、错误帧、丢包修复、暂停、两种分辨率和壁纸恢复。模拟器检查每个有效像素。该测试不包含 DDR2 芯片电气时序或物理网络。

## 上一版 lab12-ddr.1 的验证记录

- 使用 Vivado 2020.2 和 Nexys A7-100T 预设。布局后占用 20,828 / 63,400 LUT、10,407 个寄存器、127 / 135 BRAM 和 4 个 DSP。建立余量 +0.152 ns，保持余量 +0.017 ns。无内部未约束端点。
- 新版帮助和系统信息在布线完成后更新。指令映像哈希不变，重新写入数据 RAM 初始化属性，复核全部 2,048 项后重新检查时序并输出位流。从头编译时直接使用提交的内存文件即可。
- 主机端测试覆盖实际 FFmpeg 解码、GIF 时间戳、图片、视频、UDP 回环和第 480 个分片的单独补发。XSim 验证 AXI 等待、丢包、重复、暂停、页面切换和逐像素显示。尚未确认实物板卡的校准、连续播放或跨时钟稳定性。
- 时序通过后仍有跨时钟检查提示。读突发长度由稳定的行请求决定，在握手确认前保持不变，两条长度路径受 11 ns 限制，最小余量 +8.907 ns。工具另对 MIG 的两个复位同步入口以及校准状态同步器前的组合逻辑给出 CDC-10 提示。DDR2 设计还存在 MIG 内部 PLL 时钟输出缓冲类型提示。以上提示保留在检查报告里。上板请连续冷启动和复位，检查 `ddr` 状态，再反复切换照片、普通视频、全分辨率视频和桌面，确认没有画面错行、闪烁或卡死。
