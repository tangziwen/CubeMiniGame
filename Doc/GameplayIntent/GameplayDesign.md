# CubeGame Gameplay Design

## Design Intent

`CubeEngine/Application/CubeGame` 是当前唯一活跃的 gameplay 层。其他 application gameplay 目录视为旧内容，除非明确重新启用，否则不承载新的游戏设计。

CubeGame 是一款以造景为核心的数字微缩铁路模型台（Train Layout）游戏。玩家塑造山坡和谷地，决定建筑怎样依地势落位、林缘在哪里留出视线，搭出一个值得从多个角度细看的地方。即使眼前没有轨道或列车，这一处景观也可以是完整的作品。建筑、植被与其他景物的摆放是后续建造能力的主要方向。

铁路是景观中重要的动态元素。列车从树后出现、穿过村庄再消失在山脚，让玩家看到自己布置的远近层次。铺轨、设站和安排列车服务于这种体验，玩家也可以专心制作一段符合铁路常识的运行场景。

Builder（建造工作台）是新建和载入世界后的默认视图。后续玩法围绕玩家在同一张模型台上搭建、运行、观察和调整的过程展开。

## Experience

- 玩家进入世界就能俯瞰模型台，直接开始塑形、查看场景或铺设轨道。
- 编辑行为应该直接作用于世界，而不是像操作外部工具。
- 世界中的对象应该尽量可见、可检查、可命名。
- 当系统拒绝某个操作时，玩家应该获得清晰反馈。
- 铁路规则服务于可理解、可观察的模拟，玩家可以自由尝试不同布局。
- 玩家保存并重新读取世界后，应该能继续看到并编辑自己改变过的主要世界状态。

## Design

### World As Editable System

地形决定建筑、植被与轨道之间的高差和视线。玩家可以先完成一处山村，再决定铁路从山村前方经过、从后方掠过，或让这处村庄独立成景。

现实模型台提供了两种具体参照。Pendon 的 Britchcombe Farm 将农舍放在丘陵的凹处，以高大的榆树作为背景，前景留给一排村舍。[Pendon Museum 实景照片](https://pendonmuseum.com/about/the-vale-scene)

Miniatur Wunderland 的普罗旺斯用成行的薰衣草表现坡地，让修道院成为田野中的视觉中心。这类场景需要同时考虑地形轮廓、成片植被和建筑的位置。[Miniatur Wunderland 实景照片](https://www.miniatur-wunderland.com/discover-wunderland/worlds/monaco-provence/lavendelfelder)

### World Persistence

世界持久化让“编辑、观察、再继续编辑”的循环可以跨会话成立。一次世界保存应该保留玩家能感知并继续操作的主要世界事实，包括世界元信息、玩家状态、静态对象、地形编辑结果和铁路状态。

读档应该恢复玩家理解中的同一个世界，而不是只重建一张初始地图。子系统可以重建自己的派生数据和视觉表现，但长期 gameplay 真相应该来自存档中的领域状态。

### Play And Edit Loop

玩家可以先堆出山脊、绕行镜头查看背坡，再调整林缘和建筑落位。若场景中有铁路，还可以观察列车从哪些角度出现、被遮住或再次进入视野。建造工具与运行中的世界共用一个视图。

### Builder And Avatar

进入世界时，建造工作台接管镜头和世界点击。玩家在工作台上选择当前工具，随时可以收起工具并检查对象。想看看道口在行人眼中是什么样子时，可以从工作台走进场景。Avatar 是玩家在人眼高度漫步和环顾的身份，列车在同一张模型台上继续运行。结束漫步后，回到出发前的建造视角，继续手头的工作。

### Railway Simulation

铁路概念的取舍以模拟和表达为准。站点、线路、列车编组和运行方向等细节可以帮助玩家搭出心目中的铁路。玩家自行决定作品规模和完成标准。经营收支、维护费用和盈利目标均在玩法范围之外。

### Concept-first Gameplay

gameplay 概念应该尽量接近玩家和设计者会说出的概念。代码可以有技术结构，但不应该让玩家概念被低层对象吞掉。

## Game Concepts

- 世界：玩家当前正在游玩和编辑的空间。
- 玩家：设计、搭建和观察铁路模型景观的主体。
- 世界存档：一个世界跨会话保留的持久状态，包含玩家能感知并继续编辑的主要世界事实。
- Builder（建造工作台）：玩家进入世界后搭建铁路景观、观察运行并继续调整的主要界面。
- Avatar（漫步）：玩家临时走进自己搭建的景观，从地面观察作品的身份。
- 地形：通过塑形确定场景轮廓、高差和构图的基础。
- 景物：玩家为塑造场景而摆放的建筑、植被和其他物件。
- 铁路：贯穿景观的运行系统，包含轨道、站点、线路和列车。
- UI/反馈：帮助玩家理解当前选择、操作结果和系统状态的表现层。

## Concept Code Anchors

- 世界 -> `GameWorld`
- 世界存档 -> `GameWorld`
- 玩家 -> `CubePlayer`
- 建造与漫步的切换 -> `GameState`
- Avatar -> `AvatarCamera`
- 游戏 UI -> `GameUISystem`
- 建造工作台 -> `EditorPanel` / `EditorState`
- 地形编辑 -> `TerrainEditSystem`
- 铁路 -> `RailSystem`

## Critical Code Anchors

- `BuildingSystem`：当前仍承担部分放置射线、地形编辑和 rail cursor placement 辅助；它是技术锚点，不是长期 gameplay 概念归属。

## Code Rules

- gameplay 真相应由对应的 gameplay system 或明确的领域对象持有，UI 和 visual 只表达或操作这些真相。
- visual 和实际 gameplay 状态要分离；visual 可以重建、隐藏或失效，但不应该成为状态本身。
- 一个长期玩法领域通常应有一个清晰的 system 作为入口，用来管理生命周期、对外动作和每帧同步。
- UI 层负责选择玩家意图、展示参数和反馈，不应直接持有领域模型的长期状态。
- helper、config、data、view、visual、manager 等辅助结构可以存在，但默认不进入 `Game Concepts`。
- 新增代码类型时，先判断它服务哪个 gameplay 概念；只有玩家/设计师会认知的概念才进入意图文档。

## Design Boundaries

- 如果一个概念只属于当前游戏，就放在 `CubeGame`，不要因为它会渲染或 raycast 就放进引擎层。
- gameplay 类名应该优先服务游戏概念，让用户能从名字理解它在游戏里的意义。
- UI 可以选择动作和展示反馈，但不应成为 gameplay 真相的所有者。
- 视觉对象是状态的投影，不是 gameplay 概念本身。
- AI 可以自由组织具体实现，但不能把玩家概念压扁成低层数据结构。
- 当前不追求完整通用编辑器框架。
- 当前不把所有 gameplay 能力抽象成引擎通用系统。
- 当前不为旧 application gameplay 目录补设计。
