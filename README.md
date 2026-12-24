# P4-CAN FSD Lite（简体中文测试分支）

面向已具备原厂 FSD 的车主，减少重复的辅助驾驶控制功能。基于 [06066060606060/P4can-universal-unlock 的 Prerealease 分支，v3.39.0](https://github.com/06066060606060/P4can-universal-unlock/tree/f7fdb74800cd13c2bec50c92ab95668939f71cfa)。此分支沿用上游许可证声明和第三方署名，代码修改见 Git 历史。

**当前仅用于离线审阅和台架验证。没有可刷写的发行版。** 程序会向车辆发送控制请求。驾驶员监控、方向盘提醒、限速提示、踏板、挡位和灯光均涉及行车安全。请保持原厂安全机制开启，勿在道路车辆上使用本测试版。该项目与 Tesla 官方无关，不提供 FSD 授权，也不验证车辆是否已购买 FSD。

## 保留范围

| 模块 | 本分支处理 |
|---|---|
| 提醒和监控 | 保留上游 NAG、驾驶员监控、ISA 模块。驾驶员监控沿用上游独立处理路径，关闭地区覆盖调度。|
| 视觉限速 | **未提供**。该提交已移除旧版控制，启动时会清理旧配置。未移植其他版本，未用速度偏移代替。|
| 驾驶 | 保留踏板响应和 SmartShift。每次启动时禁止从旧配置自动启用换挡，保留手动换挡优先。Juniper 沿用上游对 V12 的限制。|
| 热管理 | 保留预热与温度、功率、冷却回路监控。|
| 灯光 | 保留原版拨杆远光控制和动态刹车灯。屏蔽远光爆闪、后雾爆闪、氛围灯及开门警示扩展。|
| S3XY | 保留配对、重连、踏板、预热、记录标记和重置。旧动作编号不重排，不支持的已保存动作在载入时置空。|
| 服务模式 | 只保留用户明确发起的进入请求，移除 TLSSC 恢复及防重启接口。|
| 管理 | 保留手机 Web 仪表盘、CAN 数据记录、系统诊断、固件升级和简体中文界面。保留车型选择、GPIO 及网络设置。|

保留 16 类原有功能的源码和入口。实际可用性取决于车型、车机版本及硬件。未验证特定车辆或 Android 客户端。未重新发布上游 APK 或二进制文件。

## 裁剪边界

- 移除座椅、召唤扩展、区域与地图覆盖、DCAS、变道、TLSSC 等对应的接口、启动任务或 CAN 调用路径。S3XY 采用允许列表，历史映射不能重新启用已删除的操作。
- 保留被多项功能共用的原厂状态读取、停车保护、诊断、配置迁移及部分内部定义。源码中仍有历史名称和未注册的辅助函数。
- 只打包 `zh-CN/dashboard_source.zh-CN.html`。使用 `python3 tools/build_dashboard.py` 重建 `index_html.h`。上游多语言模拟页面和预编译固件不适用于本分支。
- 既有设置可能会保留。此分支没有将所有控制改为只读。升级到其他固件后，此处的限制不再适用。

## 验证记录

在 Arduino-ESP32 3.3.12 的 ESP32-P4 postv3 头文件和 RISC-V GCC 15.2 环境中对主程序及 7 个 C 文件进行目标文件级检查。没有完成 Arduino 整机链接、REV1 构建、台架通信、实车和 OTA 测试。编译器报告了 volatile 和段属性等警告。

本地检查需要 Python 3、Node.js、C++17。界面测试在安装 jsdom 26 的开发环境中运行，所有设备响应均为模拟值。

```sh
python3 tests/test_fsd_lite.py
node tests/test_fsd_dashboard.cjs
python3 tests/test_service_settings_host.py
python3 tests/test_preheat_api_host.py
python3 tests/test_preheat_p4_host.py
python3 tests/test_s3xy_pairing_host.py
python3 tests/test_research_capture_web_host.py
```

这些检查覆盖路由、部分调度、中文面板、旧配置、手动换挡优先、预热、服务模式、配对和记录导出。部分上游测试仍依赖旧的多语言文件、目录名或已移除的模块，不能用作本分支验收。

### 未通过的测试

1. 上游 V12 决策测试期望 `P_REAR_CLOSER_TO_D`，实际为 `P_BOTH_CLEAR_TO_D`。两项都选择前进挡，但对障碍物的判定不同，未改动决策阈值。
2. SmartShift 适配器的模拟制动切换未得到预期的单次请求。已更新主机桩和开机禁用检查，未放宽原有发送断言。
3. 远光灯测试中的车身报文断言失败。用相同测试桩和上游灯光源码也能复现。未修改灯光输出逻辑以迎合测试。

在这些问题解决前，本分支不应视作可上车的稳定固件。历史版本信息见 [CHANGELOG.md](CHANGELOG.md)，上游资料见[原始说明](https://github.com/06066060606060/P4can-universal-unlock/blob/f7fdb74800cd13c2bec50c92ab95668939f71cfa/README.md)。
