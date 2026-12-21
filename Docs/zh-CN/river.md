# DreamWater 河道组件

UE 5.8。DreamWater 模块的 `ADreamRiver` 保留河道数据、渲染和查询。独立编辑模式已移除，放置工作流将来与地形工具一起设计。原有关卡中的 Actor 可继续使用。

## 数据与查询

- `SetCourse` 接收世界坐标，`RebuildRiver` 用于批量改动后的显式刷新。交互编辑时约每 0.2 秒检查一次输入变化，按需重建。在视口中显示动画需要打开实时预览。
- `SampleRiver` 返回是否为湿单元、世界速度向量（cm/s）、局部水深（cm）和尾流泡沫权重。它按水平位置查询。查询点相对水面的浸没深度请用 DreamDynamicWorldInterface 的 `SampleWater`。水位、浑浊度由 Dream Water Body 提供。水位查询使用平均面，不含逐像素细波。
- `FDreamRiverFlow::Bake` 在米制均匀网格上移植 [WateryJS reach.js](https://github.com/maxliebscher/WateryJS/blob/3218d93/src/reach.js) 的稳态河段模型。每行按阻力分配流量，累积通量变化给出横向分量，再叠加衰减尾迹并重新归一。堵塞整条河时停止稳态输运。许可见 [MIT](../../ThirdParty/WateryJS/LICENSE)。
- UV0 传递沿程与横向位置，UV1 传递两个速度分量，UV2 存储泡沫权重与行程坐标，UV3 存储水深与接触带。材质用双相位顺流采样和顶点位移绘制波纹。材质资产已包含，重新生成用 UE Python 执行 [BuildMaterial.py](../../Tools/River/BuildMaterial.py)，会更新插件中的 M_DreamRiver。

## 实现范围与限制

一条 Actor 对应一个等高、定宽的开放河段。水深使用参数化河床断面，尚不读取地形实际高度。弯道半径应大于半宽，避免网格折叠。不支持自交、分支、岛屿拓扑、变宽或任意落差。编辑器取普通静态网格 LOD0 与水面的交线凸包，每个组件只取一个外轮廓。凹陷可能被填平，实例化网格和复杂组合体需要拆为独立障碍物。打包后若没有保留 CPU 网格缓冲，则回退到包围范围圆形近似。

流场和网格由 CPU 在参数变化或加载时推导，尚无持久流场缓存。高面数动态障碍物会增加重建开销。拱水高度和微波属于材质与几何表现，未移植完整的急流自由液面求解、泡沫历史或水下光学。此版本未做低端显卡和独立打包验收。

## 验证

在 Session Frontend 中运行 `DreamWater.` 和 `DDW.Interface.Water`。河道测试与 WateryJS 的 65 个参考量对照，另测流量守恒和整段堵塞。

实机回归时，在河里放一个独立静态网格，将其移动到有水的另一位置。确认旧点重新可查询、新点被排除、泡沫尾迹随位置变化。保存重开后检查河流和水体查询，再比较同机位连续画面。
