# MyOS 版本索引

[返回首页](../README.md) · [全部标签](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tags)

`lab12-archive` 固定本次结档文档与两份位流。主线保留各阶段的提交历史。下表按功能阶段排列，M11 按计划跳过。历史版本应使用当时的主机服务、固件和位流，尤其注意网络协议与硬件配套。

## 位流校验

在仓库根目录执行 `Get-FileHash build/*.bit -Algorithm SHA256`，把结果与下表对照。基于最新主线重新综合的产物可能因工具版本、实现策略和时间戳而不同。

| 文件 | 来源标签 | SHA-256 |
| --- | --- | --- |
| [lab12_ddr.bit](../build/lab12_ddr.bit) | `lab12-ddr.3` | `fd3a469783faca2fc0a2c0ec9d0239bf1333120eaada814490fdfaed5fbaddc7` |
| [lab12_top.bit](../build/lab12_top.bit) | `lab12-final.8` | `6d1caecc7b3e8dd55b7bc4cab6c7a5385c36ea2c2e38ba6482520bfaf0d06bd9` |

## 版本沿革

从标签查看该版本所有文件，点击提交号查看具体改动。使用 `git switch --detach lab12-final.8` 可在干净工作区查看兼容版，`git switch main` 返回主线。


### 基础终端与网络功能

| 标签 | 提交 | 主要变化 |
| --- | --- | --- |
| [lab12-basic](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-basic) | [`263fe95`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/263fe95eaf17583355a84a4613905673a5bd5cf9) | 基础终端、命令与回滚 |
| [lab12-m1-m2](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m1-m2) | [`9ef2d79`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/9ef2d7996c733c5f236438209096bda068945604) | [行编辑、剪贴板和以太网](m1-m2.md) |
| [lab12-m3](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m3) | [`9458166`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/94581664860c917cdaec97fe5d39be806e65c343) | [共享文件系统与文本编辑器](m3.md) |
| [lab12-m4](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m4) | [`8a1fab8`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/8a1fab873b3b5ced435a2035ff0747fa4a28ad04) | [图片、GIF 和视频播放](m4.md) |
| [lab12-m5](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m5) | [`76769b9`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/76769b900957ad7d3dbec36247e01903ded73f0a) | [英文 Codex 问答](m5.md) |
| [lab12-m6](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m6) | [`61f8803`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/61f88030a0a8d1c31a742dcacc076673e39a0c4f) | [C++ 网络启动与故障恢复](m6.md) |
| [lab12-rc1](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-rc1) | [`6ca2539`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/6ca253977ac2ad4d8d889dc5e592b1f6642ad5de) | 第一轮集成修复与演示手册 |
| [lab12-rc2](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-rc2) | [`73f391e`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/73f391ee30bfd5911d5359015fa16f23488be79a) | Agent 文件改动预览与确认 |

### 性能、应用与桌面

| 标签 | 提交 | 主要变化 |
| --- | --- | --- |
| [lab12-m7](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m7) | [`e08452f`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/e08452f5fe2d5cda931640c72e1ae6e52ac5b472) | [命令、编辑器和文件工具扩展](m7.md) |
| [lab12-m8](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m8) | [`1571357`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/15713578be97604c098e4bb6efb3e5a0f57cd22e) | [性能计数、top 与 bench](m8.md) |
| [lab12-m9](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m9) | [`9fe23e2`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/9fe23e2e697ecd9e49aee748ea421cab90f837b7) | [自定义 C++ 应用](m9.md) |
| [lab12-m10](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m10) | [`758ceb5`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/758ceb5bdced865a1ee05e55f49485933b16d975) | [LED、开关、按键和数码管](m10.md) |
| [lab12-m12](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m12) | [`385a57e`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/385a57e45d195519ed091116053a1ad00483eabe) | [流水线采集与回放](m12.md) |
| [lab12-m13](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m13) | [`2249011`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/2249011e2602177b2443f0bfecc0a8920158af7d) | [图形桌面和文件管理器](m13.md) |
| [lab12-m13.1](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-m13.1) | [`7c565cd`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/7c565cd1a5184f1577636f77b28612ebebaf3589) | 桌面角色与追踪修复 |

### 双核整合与片内显示

| 标签 | 提交 | 主要变化 |
| --- | --- | --- |
| [lab12-final](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final) | [`7d3ba4a`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/7d3ba4a3aef5260c1a760747b3e34d5f0e14acda) | 合并小组 RV32IM 音频工作台与桌面 |
| [lab12-final.1](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final.1) | [`eb6156e`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/eb6156e5ea7b7a778826a2260b2d68d033d07653) | 整合审查与交互调整 |
| [lab12-final.2](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final.2) | [`b18820b`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/b18820bd60b6c0f8f1b345bc3f4867a888843a61) | 开机动画与音频可视化 |
| [lab12-final.3](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final.3) | [`5695e7b`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/5695e7b6ccc5ce623f54b95cc06aa0b80da4c652) | MyOS 命名、复位和音频修复 |
| [lab12-final.4](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final.4) | [`af65921`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/af65921440438adc97b8aa58abce544d779a537d) | Windows 直连与恢复脚本 |
| [lab12-final.5](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final.5) | [`3a6ffc8`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/3a6ffc8e0d0de0b5ac4b79fd31569320f72024d2) | 程序返回后保留终端与 Agent 上下文 |
| [lab12-final.6](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final.6) | [`c2ca7c6`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/c2ca7c646157da68fdbcab27888e64e3969ea857) | 桌面第八项 Tile Garden |
| [lab12-final.7](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final.7) | [`b6ce248`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/b6ce248740cfc9c9fa0cce4f69493724d2fe795f) | 动态黄昏壁纸与 W 键 |
| [lab12-final.8](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-final.8) | [`810bfc5`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/810bfc5ecc3bc35d018b733eb407c1fba6bb57d1) | G 键离线动画，片内显示兼容版 |

### DDR2 显示

| 标签 | 提交 | 主要变化 |
| --- | --- | --- |
| [lab12-ddr.1](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-ddr.1) | [`eeb8815`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/eeb8815454228e81969430945ea557026e931d48) | MIG、媒体与壁纸双缓冲 |
| [lab12-ddr.2](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-ddr.2) | [`8b5fefd`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/8b5fefdc3227649270e986007c25c7b580232eb1) | 原生桌面角色、键盘游戏操作 |
| [lab12-ddr.3](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/tree/lab12-ddr.3) | [`5838c77`](https://github.com/accursedghost197/NJU_DLCOEXP_LAB12/commit/5838c77c9dc0af096e61ffbc4d379bb08a4e047a) | 可替换的 DDR2 角色动画缓存 |

## 设计和复现资料

- [网络扩展规划](network-roadmap.md) 记录最初的设计取舍，完成范围以版本表为准。
- [双核音频设计](audio.md)、[开机动画与显示资源](visuals.md)、[整合审查](final-review.md) 记录音频合并及后续调整。
- [操作手册](usage.md)、[演示脚本](demo.md) 和 [验收记录](acceptance.md) 保留兼容版流程。新版缓存格式、时序约束和实板复核项见 [DDR2 指南](ddr.md)。
- 下载源代码不会包含上机时的共享文件、个人配置、Agent 会话或校园宣传素材。可按首页步骤生成测试素材。
