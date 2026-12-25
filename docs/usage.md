# Lab 12 操作与验收手册

[工程首页](../README.md) · [配套位流](../build/lab12_top.bit) · [主机服务](../host/lab12d.mjs)

**只测离线功能看第 1 节，完整验收按 1–6 节顺序操作。** `node` 命令在笔记本运行，板端命令名小写，逐条按 Enter。方括号表示可选参数。

[键盘](#1-离线启动与键盘) · [网络](#2-笔记本与网线) · [文件](#3-文件与编辑器) · [媒体](#4-图片gif-和视频) · [Agent](#5-英文文件-agent) · [C++](#6-c-下载与拔线运行) · [排障](#7-收尾与故障定位)

## 1 离线启动与键盘

SW1、SW15 先置 0。接 VGA 显示器、USB HOST 键盘和 PROG/UART 编程线。用 Vivado Hardware Manager → Open Target → Auto Connect → Program Device 加载 `build/lab12_top.bit`。SW0 拨到 1 再回 0，先看 MyOS 开机动画，约 1.88 秒后检查 LED0 亮、标题 `terminal` 和提示符 `>`。

**跳过动画**　直接开始输入 `hello`，首字符保留。仅想跳过可以按 Esc。SW1 置 1 时自动跳过。动画中的 LINK 只表示物理链路，IDLE 表示尚未检测到链路。服务是否可用仍以 `net status` 为准。显示器锁定信号较慢时可在画面稳定后再用 SW0 复位演示。

| 板端操作 | 应看到的结果 |
| --- | --- |
| `help [COMMAND]`、`keys` | 分组列表、单条用法、快捷键说明。输入 `hell` 后按 Tab 再回车 |
| `calc (6+1)*3` | 应显示 `21`。支持整数、括号和 `+ - * / %`，除零或溢出会报错 |
| `history`、`clear` | 最近 8 条历史、清空屏幕和回滚。Ctrl+L 保留草稿 |
| `sysinfo`、`theme dark\|amber\|green` | 显示系统和链路信息，切换默认、琥珀、绿色主题 |
| `hello`、`time` | `Hello World!`、复位后的运行秒数 |
| `fib N` | N 取 0–47。`fib 12` 得 `144`，`fib 48` 给出用法 |
| `desktop` | 方向键选图标，Tab 顺选，Shift+Tab 逆选，Enter 打开。1 文件，2 终端，3 性能，4 回放最新流水线记录（无记录时演示），5 外设，6 彩条，7 或 A 音频，8 数字合并。Esc 返回，T 回终端 |
| `trace demo`、`trace` | 离线演示或回看最近一次应用。方向键单周期，PgUp / PgDn 翻页，Home / End 首尾，N / P 定位停顿或冲刷，空格播放或暂停，Esc / Ctrl+C 返回 |
| `trace first`、`trace last`、`trace clear` | 选择以后应用开头或结尾的 256 个周期，默认结尾。clear 清除记录。[操作示例](m12.md) |
| `bench` | 运行全部基准，检查七行 PASS。可单测 `fib`、`sort`、`matrix`、`crc`、`copy`、`pipe`，如 `bench sort` |
| `bench pipe` | load-use 与 scheduled 各执行 106 条指令，停顿 32 → 0，节省 32 个周期 |
| `top` | [性能面板](m8.md) 每 500 ms 更新。空格冻结或恢复，R 重设采样基准，Esc 退出并恢复屏幕 |
| `io`、`sw`、`btn`、`btn clear` | [外设总览](m10.md)、开关值、按键当前值与历史、清历史。中心、上、下、左、右对应 01、02、04、08、10 |
| `led [HEX]`、`led on`、`led off` | 省略参数读取。试 `led 5a5a`、全亮、全灭 |
| `seg [HEX [DP]]`、`seg off` | 省略参数读取。试 `seg deadbeef 81`，最左和最右小数点亮，再关闭显示 |
| `io watch` | 按 M 切换镜像，拨 SW2–SW15 并按开发板按键。键盘 C 清除记录，Esc 返回。SW0 和 SW1 保持 0 |
| `xyz` | `Unknown Command` |
| `bars` | 白框、八条色带和四色角标。Esc 或 Ctrl+C 返回 |

| 按键 | 命令行操作 |
| --- | --- |
| ← / →、Ctrl+← / →、Home / End | 移动一个字符、按词移动、到首尾 |
| ↑ / ↓ | 优先在折行间移动，再查最近 8 条命令。向下可恢复草稿 |
| Shift 加移动键、Esc | 扩展选区、取消选择。输入会替换选区 |
| Backspace / Delete | 删除前一字符 / 后一字符，有选区时删除选区 |
| Ctrl+A / C / X / V | 全选、复制、剪切、粘贴。无选区 Ctrl+C 取消任务或清空输入 |
| Page Up / Page Down | 每次最多翻 29 行，最多回看 98 行。输入时返回末尾 |
| Ctrl+Shift+↑ | 浏览输出。方向键、Home / End 或翻页键定位，按住 Shift 选择，Ctrl+C 复制，Esc 返回草稿 |

**验收**　输入 `fib 12`，先不回车。按两次 Shift+←，再按 Ctrl+X、Ctrl+V、Enter。看到 `144` 后按 Ctrl+Shift+↑、Shift+End、Ctrl+C、Esc、Ctrl+V，输入行应出现 `144`。按 Ctrl+C 清空。连续执行三次 `help`，再翻页检查回滚。

命令行最多 127 个可打印 ASCII 字符。板上剪贴板上限 511 字节，与电脑独立。多行粘贴到命令行时换行变空格。复位会清空草稿、回滚、命令历史和剪贴板。

### DDR2 高清模式

使用 `lab12_ddr.bit` 和新版主机服务。输入 `ddr` 检查校准。看到 `DDR2 ready` 后，运行 `wall /media/campus.jpg`，等待设置成功，再输入 `desktop`。用 `wall off` 恢复内置动态背景。图片用 `view /media/nju.png`，视频用 `play /media/nju.mp4` 或 `play hd /media/nju.mp4`。详见[高清模式指南](ddr.md)。

### 动态桌面

输入 `desktop`，按 **G** 播放右下角角色表情。约 9.4 秒播完自动恢复，再按 G 可提前停止。离开桌面也会停止。

按 **W** 暂停流云、星光和水面，再按一次继续。底栏的 Pause 或 Play 提示下一步操作。暂停时仍可选应用，右上角时钟继续走。表情独立播放，两者均可离线使用。按 T 或 Esc 回终端。

[角色表情预览](../build/reaction.gif) · [动态壁纸预览](../build/dusk.gif)

### 2048 · Tile Garden

输入 `desktop`，在键盘按 8。新版 DDR2 位流支持键盘方向键或 W、A、S、D（上、左、下、右）。也可继续用板载 BTNU、BTND、BTNL、BTNR，松开再按。同值方块每步最多合并一次，分数累加合并后的数值。只有有效移动才补入新方块。达到 2048 或无路可走时，按板上中心键重新开始。键盘 R 随时重开，Esc 返回桌面。无需网线。

### 离线音频工作台

耳机或有源音箱接开发板的 3.5 mm 音频输出，先调低外部音量。终端输入 `audio`，或在桌面主页按 7 或 A，看到 `audio>` 后将 **SW15 拨到 1**。拨回 0 可静音，曲目继续推进。离开音频界面后功放会自动关闭。SW1 始终留给网络启动。

| 在哪里操作 | 输入与预期 |
| --- | --- |
| `audio>` | `play` 从头播放内置多轨曲目 Brainiac Maniac，约 2 分 03 秒，播完回音频主页。Esc 停播回音频主页，Ctrl+C 直接退出工作台。普通终端的 `play FILE` 仍播放网络视频或 GIF |
| 播放中 | V 查看 32 列峰值历史，W 切换为波形，无需回车。LED 显示电平，右侧四位数码管显示 `MM.SS`。SW15 静音时动画和计时继续。Esc 返回时恢复进入前的 LED 和数码管 |
| `audio>` | `synth` 循环旋律。试 `set vol 100`、`adjust vol -10`、`save labtone`，在下一音符听音量变化。已命名音色用 `save` 覆盖，`new` 建立新音色 |
| 合成器 | `view fx`、`view wave`、`view env`、`view lfo`、`view bank` 切换页面。BANK 页用 ↑↓ 选中，Enter 切换，Esc 返回。参数页按 Esc 回音频主页。未保存的音色会阻止返回或换音色，先 `save`，或用 `quit` 放弃并退出 |
| `audio>` | `daw` 打开 12 轨循环工作台。依次输入 `new organ`、`enter 0`、`set 0 4 c4`、`many 4 2 2 6 e4 g4 c5`，检查卷帘中的音符和循环声。音符在播放指针经过时发声 |
| DAW 轨道 | `set 起点 长度 音高`、`many 起点 长度 间隔 [次数] 音高...`，时间按十六分音符计，起点 0–127。`undo` 撤销最近一次编辑，`bar N`、`next`、`prev`、`up`、`down` 移动视图。`back` 或 Esc 退回总览 |
| DAW 总览 | `new [音色]`、`tone 轨号 音色`、`del 轨号`、`bpm 40..300`、`enter 轨号`。总览 `quit` 或 DAW 任意页 Ctrl+C 会清空本次编曲并回音频主页 |
| 退出 | 音频主页按 Esc。也可在音频主页或合成器输入 `quit`，或按 Ctrl+C。应回到原桌面或终端，旧回滚仍可读。已保存音色跨模式保留，SW0 复位或重新上电后恢复默认 |

无声时先检查 SW15、音响音量和接口，再观察 `play` 进度。音频主页本身静音，空白 DAW 需先写入音符。无需网线或主机服务。[音色参数与命令](../firmware/audio/README.md) · [DAW 编辑规则](../firmware/audio/simple-daw/README.md)

## 2 笔记本与网线

**笔记本**　用网线直连 RJ45。在 Windows 的物理以太网口设置 IPv4 为 `192.168.77.1`，掩码 `255.255.255.252`，网关和 DNS 留空。板端固定为 `192.168.77.2`。保留 Wi-Fi 供 Codex 上网。仅使用可信直连网口，协议无认证。

### Windows 快速启动和恢复

1. 先把有线网口从校园网或路由器拔下，直连已上电的开发板，确认网口灯亮。需要问答时先连 Wi-Fi。安装 Node.js 22.2 或以上版本。保留整个工程目录。
2. 普通用户双击工程根目录的 [myos-start.cmd](../myos-start.cmd)，核对网卡名称，输入 `YES`。仅修改网卡时会弹出管理员授权。脚本临时设置 IPv4 为 `192.168.77.1/30`，不设网关，不修改 DNS、Wi-Fi、VPN 或防火墙，随后以普通权限运行 lab12d。不要再重复启动服务。
3. 保持窗口打开，看到 `lab12d listening` 后，在板端输入 `net connect` 和 `net probe`，确认 `Host online`。若无响应，检查防火墙对该直连网口 UDP 4012、4013 的放行情况。
4. 保存回答和文件，按 Ctrl+C 停止服务，再双击 [myos-restore.cmd](../myos-restore.cmd) 并允许管理员授权。接回原网线后，DHCP 服务器可能分配不同地址。关闭窗口、取消授权或启动失败也可运行恢复脚本。恢复不会终止其他进程。

脚本只自动切换 DHCP 网口。已有正确的静态直连配置会原样保留，其他静态配置需手动处理。临时配置仅在本次开机有效。在原目录保留记录文件 `.myos-dhcp`（只存网卡 GUID，不提交 Git），恢复时按它识别原网卡。若已重启，运行恢复脚本清理记录。多块有线网卡时先用 `Get-NetAdapter -Physical` 查 ifIndex，再在工程根目录运行以下命令，将 3 改为实际编号。Check 只读。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\host\network.ps1 -Action Check -Index 3
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\host\network.ps1 -Action Start -Index 3
```

### 手动配置及可选检查

在仓库根目录打开 PowerShell，按需准备，再启动一次服务。**启动服务前**用 `node host/preflight.mjs --agent` 检查直连地址、端口、演示素材、FFmpeg、工具链和 Agent。跳过问答时可去掉 `--agent`。脚本不改网卡，不发送板端报文。只要有一项 CHECK 就会返回非零，按演示范围处理对应项目即可。

| 笔记本命令 | 用途 |
| --- | --- |
| `node --version` | 需 Node.js 22.2 或更高版本 |
| `node host/make_media.mjs` | 可选。用 FFmpeg 补齐测试 PNG、GIF、MP4，跳过已有文件 |
| `node host/build.mjs` | 可选。用 WSL Ubuntu 和 RV32I 工具链试编译四个内置目标，补齐缺失的示例源码 |
| `node host/codex.mjs --check` | 检查 CLI 与登录，预期 `Exec OK` 和 `Login OK` |
| `node host/codex.mjs --check-agent` | 进一步启动真实只读空会话，预期 `Agent OK`。不会提交提问，实际回复仍需板上验证 |
| `node host/lab12d.mjs` | 启动并保持窗口。检查 `lab12d listening`、UDP 4012 控制和 4013 媒体端口 |

**VGA 终端**　上电自动握手。换服务或重新接线后，先 `net connect`，再 `net probe`。重连会清空未保存回答和待确认修改。请使用同一版本的位流和服务。

| 板端命令 | 验收要点 |
| --- | --- |
| `net status` | `100 Mbps full duplex`，握手后 session 非零。可查错误、丢包和丢键 |
| `net connect`、`net probe` | 重新握手返回 `Connected`，服务应答 `Host online` |
| `ping host`、`time sync` | UDP 回显与往返时间、读取一次笔记本本地时间 |
| `net echo [TEXT]` | 回显原文，省略时回显 `hello` |
| `net test [N]` | 1–1000，默认 1000。记录 OK、first、retries 和 RTT，平均毫秒数为 sum / OK |
| `top` 内按 T | LIVE 下启动 1,000 次回显，查看 RX/TX 字节率。Esc 返回终端读取统计，Ctrl+C 退出并取消测试 |
| `net stats` | 在状态信息后显示换帧数、丢帧数、主机跳帧数及有效帧率 |
| `net cancel` | 取消当前网络任务。空闲时显示 `Idle` |

## 3 文件与编辑器

`/` 对应笔记本仓库旁的 `../lab12-share/`。路径支持绝对路径、相对路径、`.`、`..`。含空格的路径直接输入，特殊名称用 `ls` 显示的 `#编号`。首次演示用空目录，重测时换一个未占用的名称。下文的 `labtest`、`reply.txt` 和 `greet` 如有重名，后续指令也需同步更换。

| 板端命令 | 操作与预期 |
| --- | --- |
| `pwd`、`ls [PATH]` | 查看当前位置和目录。`ls /` 应有 `notes/`、`media/`、`src/` |
| `cd [PATH]` | 切换目录，省略路径回到 `/`。先执行 `cd /notes` |
| `mkdir PATH` | `mkdir labtest` 新建目录，再执行 `cd labtest` |
| `edit FILE` | `edit seed.txt`，输入 `BLUE47`，Ctrl+S，看到 `Saved` 后按 Esc |
| Ctrl+Z / Ctrl+Y | 在编辑器撤销、重做，最多 4 步。保存前核对内容 |
| 行尾 Tab | 输入 `cat se` 后按 Tab 补全文件名。多个候选时列出匹配项 |
| `grep WORD FILE` | `grep BLUE seed.txt` 应显示行号及匹配行 |
| `cp SRC DEST`、`mv SRC DEST` | `cp seed.txt a.txt` 后用 `mv a.txt b.txt` 改名，不覆盖已有文件 |
| `rm FILE` | 仅用临时文件测试。执行 `rm b.txt` 后按 N，确认仍在，再重复并按 Y 删除 |
| `cat FILE` | `cat seed.txt` 应显示 `BLUE47`。同时在笔记本核对 `notes/labtest/seed.txt` |

- **编辑器**支持 2 KiB ASCII 文本。Enter 换行，方向键与翻页键移动，Home / End 到行首尾，Ctrl+Home / End 到文件首尾。Shift 选择及 Ctrl+A/C/X/V 同命令行。Esc 先取消选区，有未保存修改时再按提示连续两次 Esc 放弃。
- **长输出**中 `ls`、`cat`、`ask` 提示翻页时按空格继续，Esc 或 Ctrl+C 退出。文件提交期间请等结果，出现 `CONFLICT` 时保留草稿并核对笔记本版本。

### 图形文件管理器

使用本版主机服务。输入 `files [DIR]`，或在 `desktop` 按 F 打开当前位置。浏览保持原终端目录不变。[界面截图与完整演示](m13.md)

| 按键 | 操作 |
| --- | --- |
| ↑ / ↓、Home / End、PgUp / PgDn | 选中、到本页首尾、前后翻页，↑ 跨页选中上一页末项 |
| Enter 或 →、Backspace 或 ←、F | 打开、上级、刷新。1 至 4 快速打开根目录、notes、media、src |
| N、D、R | 新建或编辑文本、新建目录、文件改名。名称框 Ctrl+A 清空，退格修改，Enter 确认，Esc 取消 |
| E、I、P | 指定文本编辑、图片查看、动画或视频播放。编辑器 Ctrl+S 保存，播放时空格暂停，Esc 返回 |
| Ctrl+C / X / V | 复制、剪切、粘贴文件。输入目标名后回车，不覆盖已有文件 |
| Delete、Y / N | 选中文件申请删除，确认或取消。只用临时副本测试 |
| Esc | 退出窗口，返回桌面或原终端 |

## 4 图片、GIF 和视频

| 板端命令 | 操作与预期 |
| --- | --- |
| `view FILE` | `view /media/test.png` 检查等比黑边。支持 PNG、JPG/JPEG、BMP，也可看动图或视频首帧 |
| `play [FPS] FILE` | `play /media/demo.gif` 按原帧间隔播放一次。MP4、MOV、M4V 可选 10、20、30 fps，默认 20，无音频 |
| `play 20 /media/clip.mp4` | 播放时空格暂停或继续。图片与视频都用 Esc / Ctrl+C 退出。完整播完 60 秒后用 `net stats` 查看，目标至少显示 1,140 帧 |

## 5 英文文件 Agent

等待笔记本显示 `[ask] ready gpt-6.3-astra low`。请先 `cd /notes/labtest`，确认 `seed.txt` 已保存且 `out.txt` 尚不存在。普通 `ask` 可按需向模型发送当前目录及子目录的文本。**写入先暂存，等标题显示 `Y: apply  N: discard` 后再决定。**

| 板端命令 | 操作与预期 |
| --- | --- |
| `ask QUESTION` | `ask Read seed.txt and copy its code to out.txt`。核对清单中的 New 和路径，按 N，`ls` 确认没有新文件。再发同一问题，按 Y，等 `Changes saved`，用 `cat out.txt` 检查 `BLUE47` |
| `ask Append OK to that file` | 自动承接上文。核对 Edit 路径后按 Y，再用 `cat out.txt` 确认保留原文并追加 `OK` |
| `ask + QUESTION` | 显式追问，缺少上文时提示 `No previous question` |
| `asksave NAME.txt` | `asksave reply.txt` 将本轮完整回答新建为 `/notes/reply.txt`，不覆盖，5 分钟内有效。新问题、预览、失败或取消会使旧回答失效，未完成时无法保存 |
| `askfile FILE` | `askfile seed.txt` 预览路径和大小，Y 确认，N 取消。仅解释该快照，非空 ASCII，最多 2 KiB |
| `ask /new` | 清空问答上下文和待保存回答，磁盘文件保留 |

同目录自动保留最近 6 轮读完的问答，空闲 20 分钟、换目录提问、确认 `askfile` 或重连后清空。Agent 可列目录、新建子目录、读写最多 16 KiB 的 ASCII 文件。等待回答时可执行 `time` 等本地命令，Esc 或无选区 Ctrl+C 取消。

### 用 ask 生成板端 C++ 程序

先切到 `/src`。如果之前的回答一直沿用标准输入输出，使用 `ask /new` 清除旧对话。以下例子要求改写已有的 a.cpp，另建程序可用 `ask Create add.cpp to add two 4-bit switch values`。

```text
cd /src
ask /new
ask Fix a.cpp to add two numbers using SW2-5 and SW6-9
```

主机将真实的 SDK 接口提供给 Agent。在 `/src` 下直接写入的 .cpp 会先用 WSL 试编译并检查 RV32I 镜像，失败时把诊断返回给 Agent。编译器会使用临时文件，不运行程序。只对可信代码使用此功能。看到 `RV32I OK` 后核对文件名，按 Y 保存或 N 放弃。按 Y 后执行 `netboot a`。编译通过不保证程序逻辑正确。板端程序没有键盘标准输入，字符输出在返回后显示，须在约 5 秒看门狗到期前退出。

## 6 C++ 下载与拔线运行

支持内置 `demo`、`ok`、`loop`、`panel` 和[自定义程序](m9.md)。目标写名称，省略 `/src/` 和 `.cpp`。下表预期输出对应原版示例。

| 板端命令 | 操作与预期 |
| --- | --- |
| `new NAME`、`apps` | `new greet` 新建模板，再用 `apps` 核对，不覆盖已有文件 |
| `src NAME` | `src greet` 打开源码，Ctrl+S 保存，Esc 退出。输入 `netboot gr` 后按 Tab 再回车，原模板输出 `Hello from greet` 和 `Exit 0` |
| `build NAME` | `build demo` 重新编译，记录 `Built` 后的镜像号 |
| `load NAME` | `load demo` 下载，看到 `Loaded, CRC OK` 且镜像号一致后拔网线 |
| `run NAME` | `run demo` 离线显示 `fib(12) = 144`、`Exit 0`，再用 `hello` 验证已返回终端 |
| `netboot NAME` | 接线并重新握手。自动检查源码，有变更或无缓存时重新编译，随后下载执行。`netboot ok` 得 `OK` 和 `Exit 7`，`netboot loop` 约 5 秒后显示 `App watchdog` |
| `netboot panel` | 4 秒内切换 SW2–SW15，LED 跟随拨码，数码管显示按下记录、当前按键和开关值。中心键提前退出，核对 `Panel done` 和 `Exit 0` |
| SW1 置 1，SW0 置 1 再回 0 | 自动尝试一次 `netboot demo`。无服务时应超时返回，`hello` 仍可用。结束后将 SW1 拨回 0 |

**验收自动重编译**　把 `/src/demo.cpp` 中的 `input = 12` 改为 `input = 10` 并保存，直接 `netboot demo` 应得到 `fib(10) = 55`，测完恢复原值。手动 `load` 只下载已构建版本。构建或下载时 Esc / Ctrl+C 取消。应用返回后，程序输出和退出状态接在原命令下方。当前目录、命令历史、板端剪贴板、主题和回滚内容按原容量保留。已执行镜像失效，再跑请用 `netboot NAME` 或先 `load NAME` 再 `run NAME`。

**现场验证连续开发**　保持网线连接。先执行 `cd /src`，选用未占用的程序名。每轮编辑核对文件名和 `RV32I OK`，按 Y 并等到 Changes saved。运行后不要输入 `net connect`。

```text
ask Create live.cpp to print the sum of SW2-5 and SW6-9
netboot live
pwd
ask + Change it to multiplication and print the result
netboot live
```

只开 SW2、SW3、SW6、SW8 时，第一轮应输出 8，`pwd` 应显示 `/src`，第二轮应输出 15。按 ↑ 可调回命令。Agent 沿用同一目录的问答，不会自动读取板上运行结果，需要诊断时请在问题中写明输出。正常返回、看门狗、非法取指和非法访存都走恢复路径。SW0 或重新烧录是冷启动。网络断开后重新握手、主动 `net connect`、主机服务重启都会失去原问答。

## 7 收尾与故障定位

- **无响应**　先查 `net status` 和网线，再查专用网卡地址、UDP 4012 与服务窗口。用 `net probe` 判断服务，板端未实现 ICMP ping。
- **Busy**　等待或取消前一项任务。**媒体黑屏**先试 `bars`，再查 FFmpeg、文件名和 UDP 4013。**Agent 不可用**先运行 `node host/codex.mjs --check-agent`，检查 CLI 登录、模型权限、工具隔离及项目版本。**Build first** 先在板端编译。
- **收尾**　保存文件和回答，将 SW1 置 0，在 PowerShell 按 Ctrl+C 停止服务。服务重启后重新握手，编译缓存和未保存回答不会保留。

| 实板记录 | 填写结果 |
| --- | --- |
| 离线与文件 | □ 输入与回滚　□ 复制 `144`　□ 双端文件一致 |
| 外设与编程 | □ 拨码与 LED 一致　□ 八位显示和小数点　□ 五键记录　□ `new greet` 和 `netboot greet`　□ `netboot panel` |
| 音频 | □ 整曲进度与声音　□ SW15 静音　□ 保存及切换音色　□ DAW 循环与撤销　□ 两个入口退出恢复 |
| 图形桌面 | □ `desktop` 右下角角色仅桌面可见　□ 4 回看已有应用记录　□ `files /notes` 新建并保存　□ 副本改名和删除确认　□ 媒体查看后返回列表 |
| 流水线 | □ `trace demo` 显示 STALL　□ 右键观察 WB 转发　□ N 定位 FLUSH　□ `trace first` 后运行应用，Home 处 IF 为 `10000`　□ `trace last`、`netboot loop` 后 `trace` 可回看 |
| CPU 性能 | □ `bench` 七行 PASS　停顿 ____ → ____　节省 ____ 周期　□ `top` 退出恢复 |
| 网络与媒体 | OK ____ / 1000　重试 ____　平均 ____ ms　60 秒 ____ 帧 |
| Agent 与 C++ | □ N 放弃、Y 写入　□ 取消后 No answer　□ 源码自动重编译　□ 拔线运行　□ 看门狗恢复　□ 自动引导 |
