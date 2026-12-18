# Lab 12 · Codex Agent 版使用说明

[工程首页](../README.md) · [配套位流](../build/lab12_top.bit) · [主机服务](../host/lab12d.mjs)

先把 SW1 拨到 0，最后再测试自动引导。当前版本为本地分支 `feature/ask-agent`，请从同一份工程取主机服务和位流。

**升级前**　保存草稿和重要回答，把私密文件移出 `../lab12-share/`。Agent 可以按需把当前目录及子目录中的文本发给模型，也能直接保存修改。停止旧的 lab12d 后，在工程根目录启动新版。配套位流每次都发送 `pwd`。临时使用旧位流时，重连后必须先显式 `cd /notes` 或切到目标目录，旧协议的主机目录初始为 `/`。RC1 仍按整页显示。

```powershell
Get-FileHash build/lab12_top.bit -Algorithm SHA256
node host/codex.mjs --check
node host/lab12d.mjs
```

当前位流的 SHA-256 为 `56E6147E34468460F0C59689E2C88EE11A117B09B18B458BE667DB0DBBFEE2EA`。服务只需启动一次，等到 `[ask] ready gpt-6.3-astra low` 后再测首个问题。首次预热可能仍有网络请求。

## 1. 先确认离线终端

Nexys A7-100T 的 USB HOST 接键盘，VGA 接显示器，PROG/UART 接编程线。用 Vivado Hardware Manager 加载 `build/lab12_top.bit`。将 SW0 拨到 1 后拨回 0，等待 LED0 亮起及屏幕出现 `> `。只使用离线功能时无需网线或主机服务。

在 **VGA 终端** 逐行输入，每条按 Enter。

```text
help
hello
time
fib 12
bars
```

应看到命令列表、Hello World!、复位后的运行秒数、144 和彩条。按 Esc 退出彩条。再输入一条不存在的命令检查 `Unknown Command`。

| 目的 | 操作 |
| --- | --- |
| 修改输入 | ← / → 移动，Home / End 到首尾，Shift 配合方向键选择，Ctrl+A/C/X/V 全选、复制、剪切、粘贴 |
| 复用命令 | ↑ / ↓ 在折行间移动或查找最近 8 条命令。Page Up / Down 查看历史输出 |
| 复制屏幕结果 | Ctrl+Shift+↑ 进入浏览，方向键定位，Shift+方向键选中，Ctrl+C 复制，Esc 返回输入，Ctrl+V 粘贴 |
| 停止任务 | 无选区时 Ctrl+C 取消前台任务，Esc 退出当前模式。若看到 Busy，待取消应答或重连后再发命令 |

剪贴板在板上，最多 511 字节。命令行最多 127 个可打印 ASCII 字符。复位或应用程序返回后会清空历史、剪贴板及当前目录，重要内容先保存到文件。

## 2. 准备笔记本

在 **Windows PowerShell** 进入仓库根目录。联网功能需要 Node.js 22.2 或更新版本。只做文件共享时可以跳过下面的媒体、C++ 和问答准备。

```powershell
node --version
ffmpeg -version
node host/make_media.mjs
node host/build.mjs
node host/codex.mjs --check
```

- 媒体使用 FFmpeg，建议采用已测的 8.1.2。生成脚本补齐测试 PNG、GIF 和 60 秒视频。
- C++ 使用 WSL 发行版 Ubuntu 和 RV32I 交叉工具链，安装位置与依赖见 [M6](m6.md)。自检会编译三个示例。运行服务后仍需在板端执行 build 才会更新服务进程的镜像缓存。
- 只有真实 Codex 问答需要笔记本的互联网连接和 CLI 登录。仅使用可信文件，问答及终端输出采用英文 ASCII。
- 看到 `Exec OK` 和 `Login OK` 表示 CLI 能启动且已登录。自检不发在线问题。若出现 `Codex CLI not found`，请按 [M5 排查说明](m5.md) 指定可执行文件。修改主机代码或环境变量后，重启服务，在板端用 `net connect` 重连。

### 接线后再启动服务

使用独立的有线网口直连板卡。按 [M2 操作说明](m1-m2.md) 为这个接口设置 `192.168.77.1/30`，掩码 `255.255.255.252`，网关和 DNS 留空。板端为 `192.168.77.2`，保留 Wi-Fi 上网。若有线网口正用于其他网络，建议另接 USB 网卡。无需网桥或 Internet 共享。

在 **PowerShell** 运行下列命令并保持窗口打开。主机监听控制端口 UDP 4012，向开发板发送媒体使用 UDP 4013。仅在可信直连网络使用，协议没有身份认证。

```powershell
node host/lab12d.mjs
```

在 **VGA 终端** 输入以下命令。

```text
net status
net probe
net echo hello
net test 1000
```

检查 100 Mbps 全双工、非零会话号和回显。记录首发成功率 first/sent、重试次数和平均 RTT（sum/OK，单位 ms）。不支持 ICMP ping。服务重启后可使用 `net connect` 重新握手。

## 3. 推荐的完整演示

以下均在 **VGA 终端** 输入。共享根目录对应仓库同级的 `lab12-share`，不随 Git 上传。

1. **文件互通**　执行 `cd /`、`ls`、`edit notes/demo.txt`，输入短文本或粘贴之前的 144。按 Ctrl+S，看到 Saved 后按 Esc。用 `cat notes/demo.txt` 回读，同时在笔记本核对文件。编辑上限 2 KiB。出现 CONFLICT 时保留草稿，避免复位。提交确认丢失时先核对磁盘内容。详见 [M3](m3.md)。
2. **媒体播放**　依次输入 `view media/test.png`、`play media/demo.gif`、`play 20 media/clip.mp4`。图片按 Esc 返回，视频空格暂停或继续。完整播放 60 秒后执行 `net stats`，20 fps 的实板目标为至少 1,140 帧。详见 [M4](m4.md)。
3. **英文 Agent**　执行 `cd /notes` 和 `ls`，选一个未使用的文件名。输入 `ask Create fib.txt with the first six Fibonacci numbers`，等回答结束后输入 `ask Append the next two to that file`。执行 `cat fib.txt` 核对文件，再用 `ask /new` 清空问答。普通 `ask` 自动继承同目录的最近六轮，文件写入立即生效。另有 `askfile /src/demo.cpp` 可确认后单独解释文件，`asksave reply.txt` 可另存上一条回答。详见 [M5](m5.md)。
4. **拔线执行 C++**　先 `build demo`，再 `load demo`。核对镜像号一致并看到 `Loaded, CRC OK` 后拔网线，再 `run demo`。原始示例应输出 `fib(12) = 144` 和 `Exit 0`。接回网线，修改 `src/demo.cpp` 后先重新 `build demo` 再 `netboot demo`。详见 [M6](m6.md)。
5. **恢复能力**　执行 `netboot loop`，约 5 秒后应看到 App watchdog。将 SW1 置 1 后用 SW0 复位，测试自动引导。停止主机服务并再次复位，确认超时后仍可使用 hello。结束时恢复 SW1=0，PowerShell 中按 Ctrl+C 停止主机服务。

## 4. 排查顺序

| 现象 | 优先检查 |
| --- | --- |
| 服务启动报地址或端口错误 | 确认专用网卡的 IPv4 地址已生效，关闭重复启动的服务 |
| Link down 或 unsupported link | 检查网线和链路灯，确认网卡可协商到 100 Mbps 全双工 |
| 会话号一直为零 | 检查服务窗口、直连网段和 UDP 4012 防火墙规则，再执行 net connect |
| 彩条正常但没有媒体画面 | 先用 ls media 核对文件，再检查 FFmpeg、UDP 4013 和 net stats。解码停滞会自动退出 |
| C++ 版本未变化或编译失败 | 核对同级共享目录的源码、服务进程和 WSL 工具链。netboot 优先使用最近成功构建的缓存 |

## 5. 离线检查与实测边界

在工程根目录串行运行以下命令。UDP 测试使用本机回环，问答测试默认不提交在线问题。

```powershell
node host/tests/recovery_test.mjs
node host/tests/fake_board.mjs
node host/tests/files_test.mjs
node host/tests/ask_test.mjs
node host/tests/ask_server_test.mjs
node host/tests/agent_test.mjs
node host/tests/build_test.mjs
node host/tests/media_test.mjs --minute
```

固件和 Vivado 仿真与构建命令见 [M6 验证步骤](m6.md)。新版位流使用 3,329 LUT、2,624 寄存器、49/135 BRAM 和 0 DSP。建立余量 +0.479 ns，保持余量 +0.025 ns。固件指令 26,636 B，常量 3,080 B，BSS 7,560 B，数据 RAM 剩余 5,744 B 含栈。

Agent 版通过 7 组 C 测试及 XSim 完整系统仿真，覆盖携带当前路径的问答、流式显示、文件确认与自动引导。真实模型读写和追问测试见 [M5 验收记录](m5.md)。

本机 UDP 回环完成 1,000 次回显，重试 0 次。60 秒媒体回环在模拟换帧节拍下显示 1,200 帧。实际 PHY 协商、键盘和 VGA 兼容性、直连 RTT、视频帧率、现场问答及拔线执行仍需接板验收。
