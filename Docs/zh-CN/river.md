# Dream Water 河流放置

UE 5.8。运行时类是 DreamWater 模块的 `ADreamRiver`，自定义模式位于 DreamWorldEditor。启用 DreamDynamicWorld 和它声明的 ProceduralMeshComponent 插件即可使用。无需 House Bays、Watery、Node 或网络。该版本的目标和验收范围见 [GOAL.md](../../GOAL.md)。

## 在地图上画河

1. 打开带地面和光照的关卡。地面需要阻挡 Visibility 射线。进入编辑器的模式菜单，选择 **Dream Water**。
2. 在面板输入宽度、深度、流量和首点偏移。宽度与深度单位为厘米，流量单位为立方米每秒。默认河宽 700 cm，深 65 cm，流量 2.7 m³/s。
3. 从上游向下游点击至少两个点。首点地面高度加偏移决定整段的水位。青色表示已有点，金色表示下一个候选点。两侧线标出宽度，箭头指向下游。
4. Backspace 退一个点，Esc 取消草稿，Enter 或 **Finish** 放置整条河。一次 Ctrl+Z 撤销放置。保存时保留样条、参数、材质和障碍物引用，运行时网格通过这些输入重建。
5. 选中一条河，在同一关卡中 Ctrl 多选穿过水面的静态网格，点 **Add selected obstacles**。移动石块后观察流向和尾迹。障碍物列表也可在 Details 中修改。用 **Read width, depth and flow** 读取参数，调整后点击 **Apply width, depth and flow**。细调可编辑样条，保留统一高度和单位缩放。

## 数据与查询

- `SetCourse` 接收世界坐标，`RebuildRiver` 用于批量改动后的显式刷新。交互编辑时约每 0.2 秒检查一次输入变化，按需重建。在视口中显示动画需要打开实时预览。
- `SampleRiver` 返回是否为湿单元、世界速度向量（cm/s）、局部水深（cm）和尾流泡沫权重。它按水平位置查询。查询点相对水面的浸没深度请用 DreamDynamicWorldInterface 的 `SampleWater`。水位、浑浊度由 Dream Water Body 提供。水位查询使用平均面，不含逐像素细波。
- `FDreamRiverFlow::Bake` 在米制均匀网格上移植 [WateryJS reach.js](https://github.com/maxliebscher/WateryJS/blob/3218d93/src/reach.js) 的稳态河段模型。每行按阻力分配流量，累积通量变化给出横向分量，再叠加衰减尾迹并重新归一。堵塞整条河时停止稳态输运。许可见 [MIT](../../ThirdParty/WateryJS/LICENSE)。
- UV0 传递沿程与横向位置，UV1 传递两个速度分量，UV2 存储泡沫权重与行程坐标，UV3 存储水深与接触带。材质用双相位顺流采样和顶点位移绘制波纹。材质资产已包含，重新生成用 UE Python 执行 [BuildMaterial.py](../../Tools/River/BuildMaterial.py)，会更新插件中的 M_DreamRiver。

## 实现范围与限制

一条 Actor 对应一个等高、定宽的开放河段。水深使用参数化河床断面，尚不读取地形实际高度。弯道半径应大于半宽，避免网格折叠。不支持自交、分支、岛屿拓扑、变宽或任意落差。编辑器取普通静态网格 LOD0 与水面的交线凸包，每个组件只取一个外轮廓。凹陷可能被填平，实例化网格和复杂组合体需要拆为独立障碍物。打包后若没有保留 CPU 网格缓冲，则回退到包围范围圆形近似。

流场和网格由 CPU 在参数变化或加载时推导，尚无持久流场缓存。高面数动态障碍物会增加重建开销。拱水高度和微波属于材质与几何表现，未移植完整的急流自由液面求解、泡沫历史或水下光学。此版本未做低端显卡和独立打包验收。

## 验证

在空闲测试编辑器的 Session Frontend 中运行 `DreamWater.`、`DreamWorld.Water.EditorMode`、`DDW.Interface.Water`。河道参考测试对照原版 13 个位置的 65 个量，绝对误差容限为 1e-5。另测守恒和完整堵塞。模式测试会在当前地图创建测试河道并撤销，使用没有待重做操作的测试地图。

实机回归时，在河里放一个独立静态网格，将其移动到有水的另一位置。确认旧点重新可查询、新点被排除、泡沫尾迹随位置变化。保存重开后检查河流和水体查询，再比较同机位连续画面。
