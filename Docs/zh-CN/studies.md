# DreamWater 六景运行时

新增的四个 C++ 类型都在 DreamWater 模块，无需编辑器模式或演示项目。距离单位为米，时间为秒，外部 UE 世界坐标需从厘米换算。参考 [WateryJS 3218d93](https://github.com/maxliebscher/WateryJS/tree/3218d93) 和 [MIT 许可](../../ThirdParty/WateryJS/LICENSE)。

## 水流与泡沫

先用 [河段接口](river.md) 计算流速、水深和尾流。构造一个与河段同样大小的源强度数组，每个采样点给出单位时间内的泡沫产生率。将 `FDreamWhitewater` 保留在水体实例中，按帧调用 `Advance(Field, Length, Width, Source, DeltaSeconds)`，读取 `Coverage()`。源可以来自石块尾流、速度变化或瀑布冲击能量。

该方案为本地实现的半拉格朗日网格平流。先反向追踪半步，在中点取速度，再追踪至上一时刻；使用双线性插值和指数寿命。每个子步最长 1/24 秒，单次输入范围为 0 到 1 秒。网格尺寸改变或河道堵塞会清空历史。水体切换、位置变化和时间跳跃时由调用方决定重新预热或调用 `Reset`。读取的视图只在下一次修改前有效。与上游的泡沫粒子路径算法有差异。

## 瀑布

参考 `src/plunge.js` 和 `src/plunge-kernels.js`。局部 X 向下游，Y 横跨堰口，Z 为高度。每个横向采样点缓存 `LipAt(Y)`。每帧先取 `Impact(Lip, Time)`，将其 Age 传给 `Sheet(Lip, Time, Age, Fraction)` 以构造流线，`Approach` 采样上游。冲击位置和能量决定下游输入。形状与材质覆盖率分离，水幕越薄的位置可以透光。调用方负责坐标转换和渲染。

## 外海

参考 `src/offshore/spectrum.js`。保留每片海域的 `FDreamOcean`，每个时间点执行一次 `Update(Time)`，完成后多个消费者通过 `Height(X,Y)` 取样。不要并发更新和读取。使用双峰方向谱、有限深度色散、离散频率的确定性相位和三段 64×64 CPU 逆 FFT。周期边界用 Catmull-Rom 插值。近景配置的空间周期为 88、21 和 5.75 米，两个谱峰周期为 4.25 和 2.8 秒。极端波高平滑限幅，不模拟船体动力学。

## 冰缘

参考 `src/ice/fracture.js` 的 `edgeResponse`。以 `FDreamIceEdge::Evaluate(Time)` 根据厚度（毫米）、归一化力和脚跟脚尖的动作时刻计算响应。未越过阈值的开裂及释放时刻为正无穷，若需要传入 GPU 请先处理未触发状态。动画时刻适合暂停及倒放，不能用于现实承重判断。

## 验收

在编辑器里运行 `Automation RunTests DreamWater.+DDW.Interface.Water`。各模型参考数据在 `Source/DreamWater/Private/Tests`。外海覆盖周期接缝、倒放、种子和传播方向；瀑布覆盖出流、落点、能量、飞行连续性与厚度；冰缘与上游时刻和形变做对照；泡沫输运验证平移、衰减、暂停、干区和堵塞。

六景的美术、相机和 DreamShader 演示材质位于本地回归工程，不包含在本插件中。
