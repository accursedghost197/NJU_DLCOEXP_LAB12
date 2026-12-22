# 音频集成：terminal → audio → play / synth / daw

本目录的公共控制层把原 `audio-decoder`（完整多轨乐谱）和 `synth`
（单旋律循环合成器）以及新增的 `simple-daw`（12 轨循环 DAW）接入独立音频固件。各引擎保持独立源码与符号；只有本目录的 `audio_app.c`
同时认识它们的公共入口。

## 使用

从终端输入 `audio` 或在桌面主页按 7 或 A。SW15 置 1 打开声音，置 0 静音。
SW1 只控制网络启动。进入工作台后，在 `audio>` 输入下列命令。退出时回到原入口。
[板端接线与演示](../../docs/usage.md#离线音频工作台) · [双核设计](../../docs/audio.md)

| 输入 | 行为 |
|---|---|
| `play` | 用 decoder 从头完整播放当前乐谱**一遍**；结束自动返回 audio HOME |
| `synth` | 用 synth 循环播放单旋律，进入四页全参数音色编辑界面 |
| `daw` | 进入两层循环 DAW：12 轨总览 / 单轨钢琴卷帘，详见 [simple-daw/README.md](simple-daw/README.md) |
| `quit` | 离开 audio，回到原终端或桌面（HOME 与 synth 普通输入行可用） |

播放时用 W 查看 PCM 波形，用 V 返回峰值历史。两键无需回车。播放器使用隐藏光标列 1、2 通知硬件切换视图，其他隐藏光标页使用列 0。保留第 19 行第 13、14、16、17 列的时间数字供数码管读取，行列从 0 起算。

### 退出与静音

- 在主页或合成器命令行输入 `quit` 回车，可以退出工作台。BANK 列表用 Esc 返回参数页。
- Esc 从播放器或已保存的合成器参数页回主页，在主页再次按 Esc 退出。音色有修改时先保存，或用 `quit` 放弃并退出。
- 在主页、播放器或合成器任意页面按 Ctrl+C 会退出工作台。退出合成器会丢弃未保存修改。
- 在 DAW 内按 Ctrl+C，或在 DAW 总览输入 `quit`，会清空编曲并回到工作台主页。再按一次 Ctrl+C 可退出。
- 播放器播完整曲后会自动返回工作台主页。

退出前先交付已算出的样本，再将输出停在中点 128。音频核随后通知主核关闭功放。
两核使用独立字符显存，原桌面、终端历史、配色和开机计时不会重置。
主核会清掉尚未消费的键盘事件，避免音频命令进入终端提示符。

`synth` 中命令：

```text
set <参数名> <值>       设置一个参数；osc 用波形名，其余用十进制整数
adjust <参数名> <增量>  调整一个整数参数；osc 不支持 adjust
view <fx|wave|env|lfo|bank>  切换显示页
new                     新建默认方波持续音色（需要当前没有未保存修改）
save                    覆盖当前已命名音色
save <名字>             为新建音色命名；已命名音色传名字会报禁止重命名
quit                    丢弃未保存修改并退出 audio，回原界面
```

`set` / `adjust` 会在识别参数名后自动跳到其所在页；即使值越界也跳到该页、
保留旧值并显示单行原因。synth 普通输入行中的 `quit` 与任意输入状态下的
Ctrl+C 都退出 audio 回原界面。BANK 页按 Esc 返回参数页。每次进入 synth
效果参数恢复默认值、工作副本按既有规则重建（未保存修改不保留）；已保存音色库
留在 `.data` 中，跨模式切换保留，复位后恢复初始镜像。

### DAW

`daw` 与 `play`/`synth` 平行，进入后有两个严格分层的命令页：

| 页面 | 命令 |
|---|---|
| OVERVIEW | `new [tone]`、`tone <t> <name>`、`del <t>`、`bpm <40..300>`、`enter <t>`、`quit` |
| TRACK | `set <start> <len> <pitch>`、`many <start> <len> <interval> [count] <pitch>...`、`undo`、`back`；查看 `bar/next/prev/up/down` |

固定 4/4、8 小节、128 个十六分音符格，最多 12 条单声部轨道；总览页显示
12 轨基本信息，轨道页按小节显示钢琴卷帘。音色只读复用 decoder 的 18 条
预置。BPM 和音符编辑均可在播放中生效且不重启循环。`set`/`many`/`undo`
通过影子缓冲整批提交；只有本次轨道页访问中的最近一次音符编辑可撤销，
`back` 或 `Esc` 返回总览时清除。DAW 的 `quit` 或 Ctrl+C 回 audio HOME。
实现、命令细节、完整预算与测试数据见
[simple-daw/README.md](simple-daw/README.md)。

### 页面与全部参数

- `FX`：`delay_ms`、`delay_sounds`、`delay_decay`、`detune_sounds`、`detune_cents`。
- `WAVE`：`osc`（`none/sine/square/triangle/pulse/noise/saw`）和 `vol`，以及固定
  波表的只读说明。没有任意波表样本上传入口。
- `ENV`：`venv_en/a/h/d/s/r`、`penv_en/depth/oct/a/h/d/s/r`。
- `LFO`：`vlfo_en/amt/period`、`plfo_en/amt/period`。
- `BANK`：已保存音色列表。`Up/Down` 只移动高亮（16 行滚动窗口，可循环），
  `Enter` 才切换到高亮音色并回到进入列表前的参数页，`Esc` 取消。`*` 标记
  当前发声音色，`modified/unsaved` 标记未保存状态。有未保存修改时切换到别的
  音色会被 `ERR: save current tone first` 阻止。退出 audio 或重新进入 synth 都
  丢弃未保存修改。

每个参数页底部常驻一行命令提示，`NOTES` 最多两行。ENV 的时间量单位 4 ms，
LFO 周期单位 16 ms，都是已批准的音色记录整数档位；`s` 是电平。

进入 synth 首次启动的默认音色是：`osc=square, vol=150`，音量包络为
`en=1, A=1, H=0, D=0, S=255, R=2`，其余 ENV/LFO 不启用；效果保持默认旁路
（`delay_sounds=1, detune_sounds=1`）。这给出 4 ms 起音、满电平持续、8 ms 释放
的方波。以后每次 `new` 用同一模板。

### 修改何时生效

- effects 遵循原 synth 接口：幅度等改在下一采样起算；改变 delay 间隔/层数会
  O(1) 清回声历史但不清旋律位置；detune 立即同步活跃声部且保留原有瞬态特性。
  任何成功编辑都不调用 `asy_init/asy_restart`，循环不重启。
- 音色字段只在 note-on 生效。可写工作副本被编辑；当前音符保持其在 note-on
  取得的 24 B 快照，下一音符开始才采用新 `osc/vol/ENV/LFO`。成功输出带
  `(next note)`，effects 带 `(live)`。`osc none` 让后续音符静音但音序继续走。

### 整曲播放的实时调度

控制层的取键、屏幕刷新和三套音频引擎共用 50 MHz CPU 的每样本约 2268 周期预算。
播放器不在每个空闲样本上重复遍历 30 行的脏标志，也不在出声后整行重排进度：

- `dirty_rows` 记录尚未开始的脏行。`ui_flush_step` 每次连续写同一行的最多 4 格，
  没有待刷内容时直接返回。音色库移动高亮只刷新新旧两行，滚动时刷新列表区域。
- 进入 player 后先同步备好整屏，此时 PWM 仍保持 HOME 的中点 128；完成之后才
  计算并交付第一个 decoder 样本。因此这段约 3 ms 的静音准备只延迟出声起点，
  不会拖长第一个样本或重播某个样本。
- 出声后的秒/百分比/进度条只在变化时更新对应数字或 `#` 格，不重排、不重发
  整行。整个波形算式、采样率、音序器时间轴和原有 128 静音语义均未改动。

以下周期数据来自原音频分支，整合版的实测与限制见[验证说明](../../docs/audio.md)。

用 decoder 的 RV32IM 周期模型（在临时副本上补 PS/2 键、VGA 写入和 ready 节拍
仿真，不是上板测量）运行整合固件：修复前单样本原始 CPU 周期稳态最高 **2957**，
整曲 2,712,150 个交付样本中有 **1,064,662** 个超过 2268 周期（39.25%）；按硬
件 ready 节拍统计比逐样本交付多耗 **65,562** 个周期，即平均节拍约拉长 2.4%。
同一模型下独立 decoder 整曲最高 1568、0 个样本超预算，说明瓶颈是终端控制层
叠加而非 DSP 本身。修复后稳态原始最高 **2069**（余 199 周期，8.8%），出声后
0 个超预算样本、0 个额外 ready 节拍；启动备屏阶段的 ready 脉冲只发生在 PWM
仍输出中点 128 时。模型是保守指令级估算，不代替上板示波器实测。

### 音色库与 .data

`synth/tools/mk_tonebank.py` 从同一份 `timbres.tmb` 生成
`synth/src/config/tonebank.c`：32 个 `{ AsyTimb(24 B), name[16] }` 槽全部在
可写 `.data`，前 18 槽为 decoder 原库音色及原名，其余 14 槽为空。启动时第一次
进入 synth 在 RAM 新建一个未命名方波持续音色（占一个用户槽的待保存位置）。
`save <name>` 把工作副本和名字写入该槽；名字为 1..15 个可见非空格 ASCII，
区分大小写且不可重复，一旦命名不可更改。第 32 槽用满后 `new` 报 bank full。
复位会重新装载 `.data` 初值，因此这些保存是 RAM 内保存，不掉电持久化。

## 构建与测试

在仓库根目录使用 Linux 或 WSL 的 GNU Make、Python 3 和 RISC-V 裸机 GCC 运行固件与主机测试。

```sh
make -B -C firmware all sizes
make -B -C firmware/audio test
```

在已配置 Vivado 的终端运行仿真与构建。

```powershell
vivado -mode batch -source run_cpu_test.tcl
vivado -mode batch -source run_simulation.tcl
vivado -mode batch -source run_audio_sim.tcl
vivado -mode batch -source build_board.tcl
```

主机音频测试位于 [tests](tests)：`test_tone.c` 覆盖 32 槽、18 个原名、22 个音色
字段范围、新建/保存/重命名拒绝/脏切换/满槽；`test_progress.c` 对照逐样本参考
检查 32 格和 100 个百分比边界；`test_audio_app.c` 用脚本注入真实键盘控制字节，
检查全部页、常驻提示、自动跳页、五种无效/合法编辑、`new/save/模式切换`，再用
真实 decoder/synth 输出逐样本比对：HOME `quit`/Ctrl+C、HOME 编辑输入中 Ctrl+C、
player Ctrl+C、synth 编辑输入中 Ctrl+C、synth `quit` 的返回时刻，退出前已交付前缀、
必要时的 MID(128) 停靠样本，退出后不再取键/写样本，重进时 HOME 全覆盖重绘、
未保存音色不恢复，以及整曲完整一遍后自动回 HOME。

`test_daw.c`（7,378 项）和 `test_daw_app.c` 覆盖 DAW 引擎和两层控制层：
12 轨/BPM/128 格边界、18 条音色、影子事务、批量原子校验、访问期撤销、
70×30 行宽，以及真实 `audio_app_run` 中的建轨→钢琴卷帘编辑→undo→back→
DAW quit/Ctrl+C 回 audio HOME。DAW 专用 RV32IM 指令级周期模型位于
`simple-daw/Makefile` 的 `bench`/`bench-app` 目标。

集成测试中的 `test_terminal_return.c` 检查主核按键转换、繁忙时等待、回滚和原显存内容。
`sim/audio_top_test.v` 通过 PS/2 模型驱动双核，覆盖合成器、BANK、保存、DAW 编曲、桌面播放、退出与复位，还会采集 VGA 帧。
镜像容量、地址和回归范围见[整合设计](../../docs/audio.md)。
