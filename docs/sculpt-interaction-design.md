# 雕刻交互设计（对照市面调研）

> 结论先行：现在"僵硬"不是手感参数问题，是**交互模型选错了**。目前是"点一下 = 贴一个球"，
> 而市面所有工具都是 **"按住拖动 = 一条连续笔画"**。研究论文（HPG 2025）明确把"点状编辑（spot edits）"
> 列为旧方法的局限，并给出解法：**stroke-based + 管状邻域（tubular neighborhood）+ 可定制笔刷 profile**。

---

## 1. 为什么现在硬

| 症状 | 根因 |
|---|---|
| 捏出来像"一串珠子" | 每次点击 = 一个独立球节点，没有沿路径连续生成 |
| 不知道笔刷多大、会落在哪 | 没有光标/预览 |
| 想边捏边转视角做不到 | 左键被占用，没有"雕刻 / 观察"两态 |
| 只能加、不能压平/磨平 | 只有 add / carve 两种笔刷，且 carve 是整团球 |
| 捏错了只能一笔笔往回退 | 没有 redo，没有"选中上一笔再调" |
| 不能左右对称捏 | 没有镜像 |
| 一次拖动产生 20 个节点 | 没有"一笔 = 一个对象"的粒度 |

---

## 2. 市面怎么做的（调研摘要）

| 来源 | 交互核心 | 对我们的启示 |
|---|---|---|
| **Substance 3D Modeler**（Adobe） | 一套"粘土"工具：Clay / Raise / Buildup / Inflate / Crease / Flatten / Smooth / Erase / Warp / Elastic；还有 **Brush shapes**（笔刷形状）、**Placement modes**（放置模式）、**Angle & grid snap**（角度/网格吸附）、**Symmetry**、Layers/Groups | 不是"一个笔刷"，而是**一套笔刷 + 笔刷形状 + 放置模式 + 对称 + 图层**。我们至少要做 4 个笔刷 + 对称 + 撤销栈 |
| **Blender 雕刻模式** | Draw / Clay Strips / Smooth / Flatten / Inflate / Grab / Crease…；**LMB 涂抹、Ctrl 反向、Shift 临时平滑、F 调半径、Shift+F 调强度**、笔刷光标圆圈、falloff 曲线、Stroke 沿路径按 spacing 连续施加 | **修饰键约定**是行业肌肉记忆，照抄即可降低学习成本；**笔刷光标 + falloff** 是"手感"的来源 |
| **ZBrush / 传统雕刻** | 笔触 = 沿笔画路径连续累积；Alpha/Stroke 控制形状与间距；对称、图层、遮罩 | 同上；我们暂不做 mask/图层 |
| **MagicaCSG / Womp** | 以"图元摆放 + 拖拽变形 + 平滑融合"为主，上手极快但精细控制弱 | 说明"上手容易"来自**少参数、立即反馈**；我们的笔刷也要做到"三个键就会用" |
| **研究：Interactive Stroke-based Neural SDF Sculpting（HPG 2025, arXiv 2502.02891）** | 用**管状邻域**沿用户笔画采样、支持**可定制笔刷 profile**，实现沿曲线平滑变形；明确指出此前方法只能做 spot edits | **我们的正确答案**：一笔 = 一条管状笔画（胶囊链），而不是一堆球 |

参考链接：
- Adobe Modeler 工具集 <https://helpx.adobe.com/substance-3d-modeler/desktop/create-with-clay/tools/raise-tool.html>（左侧栏可见完整工具与 Brush shapes / Placement modes / Symmetry）
- Blender 雕刻工具 <https://docs.blender.org/manual/en/latest/sculpt_paint/sculpting/tools/index.html>
- 论文 <https://arxiv.org/abs/2502.02891>

---

## 3. 设计原则（五条，决定所有细节）

1. **一笔 = 一个对象。** 按下到抬起之间的所有采样点合并成一条 `Stroke`（含路径折线），撤销一次退一整笔。
2. **先看后落。** 悬停时显示笔刷光标（大小 + 类型颜色 + 是否命中表面）；拖动时实时预览，抬起才提交。
3. **模式不打断创作。** 雕刻模式下**中键/右键仍可转视角**，转完接着捏，不用切模式。
4. **软硬可调。** 每个笔刷都有 `radius`、`strength`（融合宽度）、以及沿路径的 **spacing**（默认 0.35×半径）。
5. **可回退、可微调。** undo/redo 栈；`Alt+方向键` 微调上一笔位置、`Alt+[ ]` 调上一笔大小。

---

## 4. 交互规范

### 4.1 两个模式

| 模式 | 进入 | 左键 | 中键/右键 | 滚轮 |
|---|---|---|---|---|
| **观察 Orbit**（默认） | `Tab` 或按住 `Space` | 旋转视角 | 平移/旋转 | 缩放 |
| **雕刻 Sculpt** | `Tab` 或按住 `Space` | **画笔画** | **仍然旋转**（不退出雕刻） | 缩放 |

### 4.2 笔刷（4 个，够用且都能在 SDF 上干净实现）

| 笔刷 | 键 | 颜色 | SDF 实现 | 用途 |
|---|---|---|---|---|
| **Build 加料** | `1` | 绿 | 沿路径生成胶囊链 → `SmoothUnion` | 拉出手臂、加厚 |
| **Carve 挖料** | `2` | 红 | 胶囊链 → `SmoothSubtraction` | 挖槽、开孔 |
| **Flatten 压平** | `3` | 黄 | 在命中点按法线切半空间 → `SmoothSubtraction(半空间)` | 压平面、削平凸起 |
| **Smooth 磨平** | `4` | 蓝 | 局部形态学平均：`f' = mix(f, 邻域平均, strength)`（用小球采样的 open/close 近似） | 磨掉棱角、接缝 |

> 修饰键（行业通用，降低学习成本）：
> `Ctrl` = 反向（加↔挖，或 flatten→凸起）、`Shift` = 临时切 Smooth、`Alt` = 临时切 Flatten。

### 4.3 光标与反馈

- **笔刷光标**：屏幕圆圈，半径 = 笔刷半径投影到屏幕（命中时用 `radius / distance` 换算）；
  颜色 = 笔刷类型；**未命中表面时虚线**（提示会加在空气里）；`Ctrl` 按下时加一圈红边。
- **拖动预览**：拖动期间用 320×240 低分辨率重渲染（约 8 ms），抬起后在 512×384 重渲染一次。
- **HUD**：笔刷类型 / 半径 / 强度 / 当前笔画段数 / 总笔画数 / 帧时间。
- **提交反馈**：新笔画短暂高亮（用材质色亮 0.5 秒）。

### 4.4 快捷键总表

| 键 | 作用 |
|---|---|
| `Tab` / 按住 `Space` | 切换 / 临时进入雕刻模式 |
| 左键拖动 | 画（雕刻模式） |
| 中键/右键拖动 | 转视角（任何模式） |
| `Ctrl`（按住） | 反向笔刷 |
| `Shift`（按住） | 临时 Smooth |
| `Alt`（按住） | 临时 Flatten |
| `1`–`4` | 选笔刷 |
| `[` / `]` | 半径 −/+ |
| `,` / `.` | 强度（融合宽度）−/+ |
| `X` 按两次 | 清空所有笔画（二次确认） |
| `Z` / `Ctrl+Y` | 撤销 / 重做 |
| `Alt+方向键` | 微调上一笔位置 |
| `Alt+[` / `Alt+]` | 微调上一笔大小 |
| `M` | X 轴对称开关（一次画两笔） |
| `E` / `S` / `O` | 导出 / 存 / 读 |
| `H` | 帮助层 |

---

## 5. 数据模型与实现映射

```cpp
struct Stroke {
  int   kind;                 // 0 build, 1 carve, 2 flatten, 3 smooth
  float radius, strength;     // strength = blend 宽度
  std::vector<Vec3> path;     // >= 1 点；相邻两点 → 胶囊段
  std::vector<Vec3> normals;  // flatten 用
};
```

`build_scene()` 里每条笔画展开成：

```
build:   node = SmoothUnion     (node, CapsuleChain(path, radius), strength)
carve:   node = SmoothSubtraction(node, CapsuleChain(path, radius), strength)
flatten: node = SmoothSubtraction(node, HalfSpace(p, n), strength)   // 每次采样点一个
smooth:  node = SmoothBlend     (node, LocalAverage(node, p, radius), strength)
```

- **CapsuleChain**：`path[i] → path[i+1]` 每段一个 `Capsule`，用 `Union` 或 `SmoothUnion` 串起来；
  段数 = ⌈路径长度 / (0.35·radius)⌉，上限 64 段/笔。
- **对称**：提交时对 `path` 做 `x → -x` 再生成一条镜像笔画（两个 Stroke，同一 undo 操作）。
- **Undo/Redo**：`std::vector<SceneParams>` 快照栈（场景很小，直接快照最省事），上限 64 步。
- **拾取**：已有 `camera_ray + raycast`，直接复用；拖动时用上一次命中点做局部搜索（更快更稳）。

---

## 6. 性能护栏

| 风险 | 措施 |
|---|---|
| 每帧重建整棵场景树 | 拖动时只重建"临时笔画"并复用 base 子树（`NodePtr` 共享） |
| 笔画节点数爆炸 | 段数上限 64/笔；总段数 > 256 时提示"建议烘焙"（后续 `GridSdfNode`） |
| 预览卡顿 | 拖动预览 320×240；鼠标静止 120 ms 后升到 512×384 |
| 树太深导致 eval 变慢 | 每笔用 `Union(段...)` 平衡成两层（段数 > 8 时二分合并） |

---

## 7. 分阶段落地与验收

### P1（核心手感，约 1 天）
- 连续笔画（胶囊链 + spacing）+ 一笔一撤销
- 笔刷光标 + 命中/未命中状态
- `Ctrl` 反向；`1`/`2` 切换 build/carve
- **验收（自动）**：模拟"按下 → 20 次移动 → 抬起"，检查
  ① `scene.json` 里只有 **1 条 stroke 且 path 长度 ≥ 8**；
  ② 导出网格水密、单连通；
  ③ 相邻胶囊接缝处的法线变化率 < 阈值（不出现"珠串"）。

### P2（灵活度，约 1 天）
- Flatten / Smooth 笔刷；`Shift`/`Alt` 临时切换
- X 轴对称（`M`）
- undo/redo 栈 + `Alt+方向键` 微调上一笔
- **验收**：四种笔刷各产生可区分的几何变化；对称网格左右体积偏差 < 1%；undo/redo 后体积恢复误差 < 0.1%。

### P3（打磨，约半天）
- 拖动预览降分辨率 + 静止后升分辨率
- 笔刷 profile（硬度曲线：soft / linear / hard）
- HUD 改版（笔刷图标 + 半径条 + 笔画数）
- **验收**：拖动时帧时间 ≤ 35 ms；HUD 信息齐全。

### 不做（明确排除）
遮罩（mask）、图层、VR、细分级别、动态拓扑（SDF 不需要）、笔刷纹理。这些不影响"捏得动"。

---

## 8. 对齐度自查（做完了 P1+P2 之后，与市面差距）

| 能力 | Blender | Modeler | 我们（P2 后） |
|---|---|---|---|
| 连续笔画 | ✅ | ✅ | ✅ |
| 笔刷光标 | ✅ | ✅ | ✅ |
| 多笔刷（加/挖/压/磨） | ✅ | ✅（十几种） | ✅（4 种） |
| 修饰键反向/临时笔刷 | ✅ | ✅ | ✅ |
| 对称 | ✅ | ✅ | ✅（X 轴） |
| 撤销/重做 | ✅ | ✅ | ✅ |
| 图层 / 遮罩 / 笔刷形状 | ✅ | ✅ | ❌（不做） |
| GPU 实时（百万面级） | ✅ | ✅ | ❌（软渲染，10 万面级） |

---

## 9. 风险

| 风险 | 缓解 |
|---|---|
| Smooth 笔刷在 SDF 上不稳定（局部平均会破坏距离场性质） | 只对 `|f| < r` 的窄带做平均，并重新缩放 Lipschitz；失败就退回"轻量 carve+fill"近似 |
| 笔画节点多了变慢 | 段数上限 + 二分合并 + 提示烘焙 |
| 软渲染下 512×384 拖动预览掉帧 | 预览降到 320×240，静止后升级 |
| 交互改动破坏已有测试 | 每次提交跑 `ctest` + `selftest`（现在 78 断言 + 6 模型 + 笔画检查） |
