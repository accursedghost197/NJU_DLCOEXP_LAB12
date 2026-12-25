# MyOS · Lab 12 现场验收演示流程

适用版本 **lab12-final.8** · 全程联网 · 预计 7–9 分钟，另留出模型响应时间

**演示主线**　先让老师看到终端、桌面和网络，再现场开发一个拨码计算器。第一次执行得到 **8**，不改拨码，直接追问改成乘法，第二次得到 **15**。最后回放刚才那段程序的五级流水线。

> 除准备和收尾外，代码块均在开发板终端逐行输入，每行按 Enter。看到新提示符再输入下一条。若只有 5 分钟，保留第 1、3、5、6、7、8 节，跳过媒体播放和选演。

## 0　到场前准备

- [ ] 在 Delivery 的 `lab12` 文件夹中找到 `build/lab12_top.bit`，用 Vivado Hardware Manager 加载。请使用 final.8，以便演示动态桌面和游戏。
- [ ] 接 VGA、USB HOST 键盘、音响和直连网线。拨码先全部置 0，尤其是 SW0 复位、SW1 自动网络启动、SW15 功放。
- [ ] 笔记本连 Wi-Fi，打开 `lab12-share/src` 供现场对照。使用 DHCP 的直连网口可双击 `lab12/myos-start.cmd`，确认网卡后输入 `YES`。保持服务窗口打开，确认 `lab12d listening` 和 `[ask] ready gpt-6.3-astra low`。只开一个服务。
- [ ] 检查 `show.cpp` 未被占用。重复演示改用 `show2` 等新名字，后续命令同步换名。原有程序保留。
- [ ] 从 GitHub 首次部署时，先在仓库根目录用 `node host/make_media.mjs` 生成通用素材，`node host/build.mjs` 试编译内置示例。南大素材只在本地 Delivery 中。需要环境预检时，在服务启动前运行 `node host/preflight.mjs --agent`。

## 1　从开机进入终端 · 45 秒

显示器锁定后，将 SW0 拨到 1 再回 0。等开机动画结束。输入 `hell`，按 Tab 补全为 `hello`，回车看到 `Hello World!`。

```text
help
time
fib 12
calc (6+1)*3
```

依次展示命令分类、开机秒数、斐波那契结果 144 和计算结果 21。按 ↑ 调回上一条，退格把 3 换成 4，回车得到 28。

**给后面留一个验证点**　输入 `fib 12`，暂不回车。按 Ctrl+A、Ctrl+X，把它剪切到板端剪贴板。后面不要再复制其他内容。

## 2　切换到桌面和音频 · 45 秒

```text
desktop
```

按 G 让右下角角色动起来。按 W 暂停流云和水面，角色继续播放。用方向键移动焦点，再按 W 恢复壁纸。约 9.4 秒后角色回到原图，也可以再按 G 提前结束。按数字 8 进入数字合并游戏，按板上的上、左、下、右按钮各一次，观察棋盘与得分。按 Esc 回桌面。按数字 7 进入音频工作台。看到 `audio>` 后输入下面这条命令。

```text
play
```

调低音响音量后打开 SW15。按 W 看实时波形，按 V 看峰值，观察 LED 电平与数码管计时。按 Ctrl+C 回到桌面，将 SW15 归零，再按 T 回终端。

**过渡**　“刚才的界面和音频由开发板本地运行。接下来用网线访问笔记本上的文件。”

## 3　确认网络，打开校园素材 · 1 分钟

```text
net connect
net probe
ping host
ls /
```

看到 `Connected`、`Host online` 和往返时间。根目录应包含 `media`、`notes`、`src`。物理链路亮灯只说明网线接通，以 `Host online` 判断服务可用。

```text
files /media
```

用 ↑↓ 选中 `nju.png`，按 Enter 看校徽。Esc 返回文件管理器，再退出到终端。接着播放宣传片，空格暂停、再按空格继续。等播放结束或按 Esc 退出，再查统计。

```text
play 20 /media/nju.mp4
net stats
```

时间紧可改播 `play /media/nju.gif`。没有南大素材时用 `view /media/test.png`、`play /media/demo.gif`。笔记本负责解码，开发板接收图像并输出 VGA。视频不含音频。

## 4　让老师先看到外设响应 · 30 秒

```text
netboot panel
```

等应用启动，4 秒内拨 SW2、SW3，按开发板上的方向按钮。LED 跟随拨码，数码管反映拨码和按键。中心按钮可提前退出。看到 `Panel done` 和 `Exit 0` 后，把拨码全部归零。

**过渡**　“刚才跑的是预置程序。现在现场建一个源文件，让 Agent 改写它，再由板上的 RISC-V CPU 运行。”

## 5　新建程序，让 Agent 编写加法器 · 1–2 分钟

```text
cd /src
apps
new show
cat show.cpp
ask /new
```

先用 `apps` 确认名字空闲，再创建模板。对照电脑的 `lab12-share/src/show.cpp`。`ask /new` 只在第一轮前执行一次。

```text
ask Rewrite show.cpp to print the sum of SW2-5 and SW6-9 using read_switches(). Return 0.
```

1. 等待回答。若提示 Space，按空格读完。核对 `Edit /src/show.cpp` 和 `RV32I OK`。若改动不符，按 N 放弃。
2. 按 Y，等 `Changes saved`，再输入 `cat show.cpp`。检查两组输入是否分别右移 2 位和 6 位后取低 4 位。
3. 指给老师看电脑上的同一文件。这里的 `RV32I OK` 表示主机试编译和指令检查通过，程序还没有在开发板上运行。

## 6　分步编译、下载、执行 · 1 分钟

```text
trace first
build show
load show
```

- `trace first` 选择后续应用最初的 256 个周期，要在执行前设置。
- `build show` 让笔记本交叉编译。等到 `Built`，记下镜像号。
- `load show` 把镜像装入开发板 BRAM。等到 `Loaded, CRC OK`，核对镜像号一致。**保持网线连接。**

只打开 **SW2、SW3、SW6、SW8**，其余拨码为 0。把这组输入保持到第二次运行结束。

| 输入 | 从高位到低位 | 数值 |
|---|---|---:|
| SW5 至 SW2 | 0011 | 3 |
| SW9 至 SW6 | 0101 | 5 |

```text
run show
pwd
```

预期得到 **8** 和 `Exit 0`，然后看到 `/src`。按 ↑ 调出上一条命令，按 ↓ 回空行。按 Ctrl+V 粘贴第 1 节留下的 `fib 12`，确认内容后按回车，应输出 144。按 PgUp / PgDn 展示回滚并回到底部。

## 7　不再指定文件名，追问改成乘法 · 1–2 分钟

**不要复位、重新握手、切换目录提问或执行 `ask /new`。** 直接输入下面这句，刻意省略程序名。

```text
ask + Change it to multiplication. Keep the same inputs, print the result and show it on LEDs. Return 0.
```

核对仍是 `Edit /src/show.cpp` 和 `RV32I OK`，按 Y 保存。没有出现改动确认时不要运行旧代码冒充新结果。

```text
cat show.cpp
netboot show
```

确认代码包含乘法和 `set_leds`。同样的输入 3、5，这次应得到 **15**、`Exit 0`，LED0 至 LED3 点亮。用 `netboot` 可以自动检查源码变化、编译、下载和运行。手动 `load` 只取上一次构建的镜像。

**讲解**　“应用返回后，当前目录、历史和网络会话都保留了。第二轮没有重复文件名，Agent 仍然能修改同一个文件。” Agent 不会自动看到运行输出，需要诊断时在问题里给出结果。

## 8　回放刚才的程序 · 1 分钟

在执行其他应用或 `trace demo` 前输入：

```text
trace
```

| 依次操作 | 指给老师看 |
|---|---|
| 看左上角，按 Home | `APP FIRST` 表示本次应用的开头。第一拍 IF 应是十六进制入口地址 `10000` |
| 连按 → 两三次 | 第二拍 IF 为 `10004`，ID 为 `10000`。沿地址追踪取指、译码、执行、访存、写回五级 |
| 空格，再按空格 | 自动播放和暂停。高亮行是选中的周期，下方可看 EX 指令、ALU 结果和转发来源 |
| 按 N 或 P | 找下一处或上一处停顿、冲刷。若当前窗口没有事件，直接进入下方选演 |
| Esc | 返回原终端，之前的输出仍在 |

**讲解**　“这里的每行是一拍，同一行的五个地址是这个周期各级正在处理的指令。回放的是刚才应用的采样记录，程序已经结束。”

## 9　按剩余时间选演 · 30–90 秒

**稳定展示冒险。** 这一段会覆盖上面的应用采样，务必放在真实程序回放之后。

```text
bench pipe
trace demo
```

两段代码各执行 106 条指令，调度后停顿从 32 次降为 0。回放标识变为 `ROM DEMO`。首个 STALL 处按 →，观察 MEM 空泡和 Forward A 的 WB 来源。按 N 找 FLUSH，再按 → 看错误路径被丢弃。Esc 返回。

**演示异常恢复。** 如果老师关注死循环，执行下面三条。第二条约 5 秒后显示 `App watchdog`，返回提示符再输入第三条。

```text
trace last
netboot loop
trace
```

用 End 看最后一个周期，再按 ← 检查循环地址。Esc 退出，输入 `hello` 验证终端仍可用。下次看程序入口前记得切回 `trace first`。

## 10　收尾和备用路线

保存文件，关闭 SW15。笔记本按 Ctrl+C 停止服务，再双击 `myos-restore.cmd` 恢复 DHCP。最后收线。

| 现场情况 | 直接处理 |
|---|---|
| Agent 等待太久 | Esc 取消。执行 `trace first`、`netboot demo`、`trace`，用内置的 fib(12) = 144 继续演示 |
| 第一轮成功，第二轮没有上文 | `pwd` 核对目录，必要时 `cd /src`。改用 `ask Read show.cpp and change addition to multiplication`，确认保存后重新运行 |
| 显示 `Build first` 或镜像号不符 | 核对文件名，用 `netboot show` 重新构建和加载。程序运行后已加载标志会清除 |
| 服务不通 | 查服务窗口和 `net status`，必要时重新 `net connect`、`net probe`。重连会清空问答，重新指出源文件即可 |
| 开机提示 `Boot timeout` | SW1 归零，普通联网不需要自动启动。终端可直接继续使用 |
| 回放显示 APP LAST | `trace first` 只影响下一次运行。重新执行 `netboot show`，再输入 `trace` |
