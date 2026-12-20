# simple-daw：命令驱动的 12 轨循环 DAW

两层、纯 C、定点 DSP 的简易 DAW。固定 4/4 拍、8 小节、128 个十六分音符
循环格，最多 12 条单声部轨道，每条轨道从 audio-decoder 的 18 条只读音色中选
一条。全部代码位于本目录；`audio-decoder` 未被修改，相关算法复制到
`src/daw.c` 并统一使用 `daw_`/`DAW_` 命名。

## 使用

在原 terminal 进入 `audio`，再输入：

| 输入 | 行为 |
|---|---|
| `daw` | 进入 DAW 总界面（0 轨、120 BPM） |
| `play` / `synth` | 保持原有行为 |
| audio HOME 的 `quit` / Ctrl+C | 仍退出 audio、回普通 terminal |

DAW 内：

- 总界面命令：`new [tone]`、`tone <t> <name>`、`del <t>`、
  `bpm <40..300>`、`enter <t>`、`quit`。
- 轨道界面命令：`set <start> <len> <pitch>`、
  `many <start> <len> <interval> [count] <pitch>...`、`undo`、`back`
  以及查看命令 `bar <1..8>`、`next`、`prev`、`up`、`down`。
- `Esc` 等价于轨道界面的 `back`。`Ctrl+C` 在 DAW 任意一层停止 DAW、把 PWM
  停到中点 128、返回 audio HOME；不会直接退出到 terminal。DAW 的 `quit`
  也返回 audio HOME。
- `start/len/interval` 都是全局十六分音符格号/格数，范围 0..127 或正长度；
  `start+len<=128`。音高使用 C1–B7 科学音名，C4=MIDI 60，接受 `#` 和 `b`。
- `many` 指定 `count` 时必须全部放得下；省略时按 `interval` 从 `start` 填到
  本轮末尾。音高列表循环取用，单一音高就是一个元素的列表。
- 只有本次进入某轨道页面以来最近一次 `set`/`many` 可被一个 `undo` 撤销；
  `back` 离开页面即清除该撤销。删除轨道、修改 BPM/音色本身不可撤销。

18 条音色名：`lead-sine`、`lead-vibrato`、`pluck`、`square-lead`、
`square-layer`、`arp-square`、`bass-triangle`、`bass-square`、`kick`、
`snare-noise`、`pulse-wide`、`pad-sine`、`organ`、`noise-hit`、`click`、
`noise-soft`、`saw-orchestra`、`saw-weak`。

## 实时实现

- `daw_next_sample()` 每个 22,050 Hz 样本只推进 Q32 十六分音符累加器、在格
  边界扫描 12 个槽位、渲染最多 12 个声部并混音/限幅；没有除法、浮点、
  `malloc` 或大数组清零。除法只出现在进入 DAW 的 18 条音色预计算和人工
  `bpm` 命令中。
- 音色包络/LFO 参数离线为每条音色预计算；释放使用 Q16 倒数乘而不是运行中
  除法；基音步进来自 84 项 MIDI 24..107 查找表。
- `set`/`many`/`undo` 使用第 13 个音符缓冲做事务影子：音频继续读旧缓冲，
  `daw_service()` 每帧只复制/修改 16 个槽位，最后一次交换缓冲号。不会出现
  半条命令被听见。单条最坏 128 音批量命令约 16 个音频帧（<1 ms）完成。
- UI 不再每帧扫描全部脏行。DAW 播放时总界面通常只刷新进度行，以及
  `NOW/LEFT/STATE` 真正变化的轨道行；轨道钢琴卷帘在格变化时只刷新标题中的
  播放位置。整屏重绘只在进入页面、提交编辑或显式换页时发生。

## 构建与测试

```powershell
mingw32-make -C firmware/audio/simple-daw test
mingw32-make -C firmware/audio test
mingw32-make -C firmware sizes all
```

- `test_daw.c`：7,322 项主机检查，覆盖 12 轨上限、BPM/相位、128 格边界、
  实时触发/抢占、全部 18 条音色的非静音输出、批量填满/精确 count/原子拒绝、
  一级访问期撤销、确定性，以及两层命令/钢琴卷帘/70×30 行宽。
- `test_daw_app.c`：脚本驱动真实 `audio_app_run`，覆盖 HOME → DAW → 建轨 →
  改 BPM → 轨道页 `set/many` → `undo` → `back` → DAW `quit`/Ctrl+C 回 audio
  HOME → HOME 退出；同时检查实际非中点样本、MID 停靠、光标和界面文本。
- `make -C firmware/audio test` 还运行原有 tone/progress/synth/decoder/
  terminal 返回测试，当前全部通过。

## 周期模型

用复制到本目录的 RV32IM 指令级 `rvsim` 模型（不是上板示波器）：

- 纯 DSP 最坏构造：12 轨每格都触发、每轨一个音，5,000 个样本中 4,999 个
  ≤2,268 周期；10,000 样本中 3 个格边界样本超预算，最坏 3,199。
- 完整 `audio_app_run` 集成（12 轨 `pulse-wide` 每格触发 + 键盘命令 +
  UI 刷新）跑 300,000 个交付样本：**298,121 个 ≤2,268 周期，占 99.37%**。
  超出者主要是进入/提交/整屏重绘的过渡帧，稳态密集发声帧在 2,000–2,200
  周期附近。

```powershell
# 纯引擎密集基准
mingw32-make -C firmware/audio/simple-daw -B bench TONE=16 SAMPLES=10000
# 完整 audio_app + UI + 命令事务
mingw32-make -C firmware/audio/simple-daw -B bench-app SAMPLES=300000
```

## 当前固件占用

RV32IM `-O2 -flto` 最终固件：`.text` 64,272 B、`.rodata` 59,872 B、
`.data` 1,312 B、`.bss` 37,328 B。数据 RAM 静态占用 98,512 B；加 8 KiB
链接脚本栈预留后 106,704 B，128 KiB 数据 RAM 还剩 24,368 B。DAW 新增的
12 轨影子缓冲、音色模板、声部和撤销日志均在本预算内。

Vivado 2020.2 全流程已重新通过：`LAB12_BITSTREAM_PASS`，CPU 域最差 setup
slack +0.809 ns、hold slack +0.046 ns，最新位流已写入
`build/lab12_top.bit`。实板试听/示波器测量未执行；周期比例来自上述指令级
模型，上板后仍应实听检查功放与键盘操作。
