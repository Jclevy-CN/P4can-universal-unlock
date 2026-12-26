# FSD Lite.4.11 候选版：代码审查及回归记录

- 日期：2026-12-27
- 审查基线：`fsd-lite` / `0d4e99bf6e20d8464346314b2c68fb0b5496460f`（4.10）
- 范围：车型/总线能力，CAN RX/TX、恢复与任务并发，SmartShift，灯光与开门警示灯，配置/NVS 与重置，Web/OTA/Wi-Fi，S3XY/BLE，诊断及构建/回归。
- 方法：源码静态审查、现有主机端测试、针对方向盘远光按键新增纯逻辑及真实运行时模拟测试。未连接车辆，未验证真实总线电气行为、车型实测灯光或硬件固件。不是功能安全认证。

## 一、本次适配

参考 AmenYang/P4-CAN-Universal-v3.35.3 的按键输入与灯态反馈思路（main，
[输入处理](https://github.com/AmenYang/P4-CAN-Universal-v3.35.3/blob/main/lighting/lighting_runtime.h#L298-L331)），未移植其持续按键补发或强制灯光决策代码。
在常规构建直接开放 Juniper/Highland 的配置入口，根据独立车型能力选择输入。传统 3/Y 保留原拨杆路径；YL BODY 路由尚未验证，AP 远光不开放。

按键方案是**原车联动、反馈确认**，不是强制覆盖原车远光：
- 只接受正确 BODY/MUX1 的真实输入（现有内容回环过滤），见过松开才接收新按下。
- 持续按压至少 2.5 秒（本地保守识别阈值，并非 OEM 精确计时）且确认原车 LATCHED 灯态才显示运行。
- 再按、原车降光/故障、输入/反馈过期、AP 退出、CAN 恢复及配置修改均结束会话，不自动恢复。
- AP 且许可开启时由原车独占该远光按键，避免既有三连/长按爆闪和常亮互相抢占；退出 AP 后恢复原爆闪逻辑，需新的物理按压。
- 按键路径不额外发送远光请求，不承诺在原车 AP/FSD 拒绝常亮时也能点亮。需车型只读采样验证后再评估进一步控制支持。
- 无新 NVS 字段，保留原许可；运行状态不持久化。手动后雾灯仍按秒，自动后雾灯仍按完整次数。唯一涉及后雾灯分发的行为变更：过滤掉已认定的自发 0x3C2 回环，避免把它计为物理双击。

## 二、总体评价

架构已有良好基础：纯逻辑头文件与硬件适配一定程度分离；SmartShift 输入有效期、单刹车周期、发送屏障、恢复取消和手动让位；灯光依赖模板及超时；门灯以原车反馈和所有权交还为主；配置双槽+CRC+提交代次；首页只读且支持无 CAN 状态；BLE 有安全及配对测试。仍非生产/道路级质量：公共安全边界、TX 最终复核、底层驱动来源验证、编译与测试闭环存在缺口。不要仅凭软件模拟通过判定适合道路使用。

### 高优先级（未在本次跨模块改动中修复）

| ID | 模块与源码 | 观察和影响 | 建议 |
|---|---|---|---|
| H01 | `web_api.h` 2253–2305、2731、6579–6667 | 默认/降级 Wi-Fi 使用固定弱口令，控制、重置、OTA 路由未见独立应用级认证；接入 AP 的客户端权限边界不足。OTA 流中未见应用层签名验证，不据此断言底层 Secure Boot 关闭。 | 首次设备独立随机密码、认证会话、写操作防跨站请求、OTA 签名及版本策略，验证维护模式；取消固定弱密码降级。 |
| H02 | `lighting_runtime.h` 650–742 | 输出在设置锁内准备，释放锁后才发送；后雾灯已有再次检查，但远光/动态刹车灯 BODY 请求没有等价的最终输入、反馈、模板复核；RX 可在其间更新，导致旧决策出队。 | 建立统一 request generation + 最终提交检查；验证旧帧不在取消/恢复后出队。不要在关键区进行阻塞驱动调用。 |
| H03 | `lighting_strobe.h` 109–129、430–470；`lighting_bridge.h` 170–175 | AP 路由本次已独立，但历史远光爆闪 capability 恒 true，未验证车型仍有自动猜测输入回退；BODY 拓扑和 API 开关边界不一致。 | 统一所有灯光功能 profile capability、API、UI 与输出限制；未确认车型仅诊断，不以收到任意帧推断写能力。 |
| H04 | `tools/verify_p4_twai.py` 13、59–70；`tools/p4_twai_driver_patch.json`；CI | 源码验证测试报 Native driver approved patch changed。实际 patch SHA256 与硬编码批准值不同。按现有 patch 重建能逐字节匹配驱动，但这不能证明已审核。CI 没有调用该来源验证。 | 审核每个驱动补丁与 IDF 版本差异、重建确认、签核后同步固定 SHA；把来源验证和真实 ELF/IRAM 验证列为发布门槛。不得为通过而直接更新预期值。 |
| H05 | `automatic_shift/gear_shift_runtime.h` 461–668；`p4_can.h` 271–316 | 当前自动换挡有多重门控，但纯逻辑/模拟入队不代表实际换挡生效或道路安全；TX 入队和真实总线 ACK/挡位反馈需区分，物理手动干预到取消的最坏时延未测量。 | 隔离 HIL 停车/挡位/速度/制动组合、断线和排队故障验证，记录请求/入队/确认/取消时延；不扩大换挡许可。 |
| H06 | `lighting_reference_pure.h` 1405、1432–1467、1548–1583、`lighting_runtime.h` 668–674 | 动态制动灯读取字段存在 TODO，双路 OR 可组合不同时刻的刹车/深踩状态；点亮时挡位检查而保持期只检查速度，挡位变化且速度仍高时可能继续请求。 | 优先停用，或先验证 DBC/物理灯，再按同源采样、挡位及反馈重新设计；本次未改。 |
| H07 | `door_hazard.h` 293–320、377–411；`lighting_strobe.h` 375–410、462–470 | 门灯和远光爆闪分别发送相同 CAN ID 的不同 MUX。TX 互斥只防软件并发，不等于 OEM 帧时序仲裁；回环基于内容+时间，没有可靠身份，可能把物理同值帧误判，或漏掉回环。 | 统一按 bus/ID/MUX/字段拥有权、帧来源和时效进行合成；台架分析同 ID 竞争与 bus-off；门灯与远光各自取消及交还不宜依赖猜测。 |
| H08 | `lighting_reference_pure.h` 342–369、`lighting_runtime.h` 675–685、705–713 | 既有拨杆 AP 远光反馈把 3F6 FAULT 视为 lit，且 BODY 决策在运行态继续更新，原车 OFF/FAULT 与用户取消语义未充分分离。新按键路径不复用该持续补发。 | 为旧拨杆路径单独制定 fail-closed、OEM 优先、反馈故障不再持续补推的方案；需用户确认兼容行为。 |

### 中优先级

| ID | 源码 | 观察 / 建议 |
|---|---|---|
| M01 | `config_transaction.h` 45–76 | save 只读提交代次、未检查已提交槽，写入新代次成功后未全量 load 校验。若旧提交槽已坏，新 save 可报成功而重启因旧槽校验失败进入故障。补充两槽损坏/恢复测试并明确显式修复流程。 |
| M02 | `web_api.h` 3973–3989、4087–4124 | 设置重置包含旧门灯命名空间和 features，已补 H01 遗漏。多 namespace 清理仍非事务，失败可能留下部分清理配置。维护失败保持停发，重启后统一恢复；增加掉电中断测试。 |
| M03 | `web_api.h` 2269–2275 | Wi-Fi SSID 与密码分别写，第二项故障会留下混合配置。采用整组写入、读回验证和回滚。 |
| M04 | `lighting_runtime.h` 261–289 | 任何设置保存会重置全部灯光运行态；氛围/雾灯有部分所有权交还，但动态制动、远光爆闪的旧输出与用户体验仍需验证。按模块配置差异最小化重置，明确停用/交还。 |
| M05 | `lighting_runtime.h` 378–442、`lighting_reference_pure.h` | 反馈最小 DLC 校验、字段 SNA/FAULT 及实测证据不完全统一；部分注释仍保留参考逆向的旧索引。建立逐信号字典、车型/版本/总线/校验来源，区分实测与候选。 |
| M06 | `web_api.h`、`vehicle_logic.h`、`lighting/lighting_web.h`、`lighting_bridge.h` | Lite 移除入口后仍保留大体量历史功能与不编译的 adapter（如旧 lighting_web）。同义配置/状态及重复文档易混淆。建立功能清单和编译可达性清理，删除前做来源和回归对照。 |
| M07 | `tests/`、`.github/workflows/fsd-lite-regression.yml` | 47 个扩展测试脚本仅 21 绿，26 非绿。部分原版测试查询已经移除的功能、路径/文件名错误，另有实际断言、编译警告和来源 pin 失败。按 active/retired/environment/real-failure 分类，不能删除断言来制造绿色。 |
| M08 | `p4_can.h` 271–316、`lighting_bridge.h`、`web_api.h` | TX 成功计数主要表示 twai API 接收而非物理灯态、实际 ACK、车辆动作。UI 应区分 generated/enqueued/on-bus/confirmed/released，明确读数新鲜度。 |
| M09 | `s3xy_ble.h`、`p4_ble_security.h`、`tests/test_s3xy_security_host.py` | BLE 配对/密码学测试部分通过，安全测试因 sketch 文件路径不匹配未执行完整覆盖。不能据此判定密钥生命周期、断线重配对和权限均通过；修复测试路径并补实机重连。 |

### 低优先级 / 质量治理

- 统一静态断言、严格编译警告、命名/注释（例如 “无杆” 应描述远光输入，而非转向拨杆），将生成后的 gzip dashboard 与源同步纳入 CI。
- 诊断保留独立环形缓冲及容量指标，增加 CPU/栈高水位、CAN RX 堵塞、TX 等待分位数；目前无法据主机测试验证 5/10 ms 任务最坏时延。
- 将历史未实现功能、实验开关和实测车辆矩阵分开；减少技术债，不在本次灯光修改中顺带改写 SmartShift 或安全相关控制。

## 三、验证结果

本地使用 g++ C++17、Python、Node。ASan/UBSan 主机用例禁用 LeakSanitizer（当前执行环境不支持 ptrace 下泄漏扫描），保留地址/未定义行为检查。
- 新增 `tests/test_ap_button.cpp`：通过。
- `tests/test_lighting_runtime.cpp`：普通和隔离台架宏各一套；通过，含原车已常亮不能误启动、短按、长按确认、取消、陈旧输入/反馈、AP 丢失、车型 API 拒绝与关闭、原车优先、无新远光 TX、原有后一系列灯光回归。
- NVS 配置事务、HOME 状态、SmartShift host（107 + 418 + 179 项纯逻辑检查及真实 adapter 模拟）、开门警示灯、车辆上下文、Lite 路由、HOME JS、氛围灯 JS：已通过。
- 扩展测试 47 个：21 通过 / 26 未通过。包含上述 SmartShift、door-hazard、vehicle-context；不是额外 47 个独立通过用例。
- 非绿主要分类：旧功能/路径失配（R79、DCAS、召唤、TLSSC、旧 dashboard 等）；warning-as-error（CAN error export、TWAI diag）；旧策略哈希与 TWAI 补丁固定值不匹配；R79 cycle / web 断言失败；Windows 打包脚本缺少 powershell.exe。尚未逐项修复。
- dashboard DOM 缺少 jsdom；移动布局 Playwright 缺 Chromium。REV3.2 真正 Arduino 编译未执行（本地无 arduino-cli/ESP32 SDK）。PR workflow 已添加目标分支触发及纯逻辑测试，待 CI。这些不能算通过。

## 四、建议处理次序

1. 发布阻断项：认证/OTA 安全，TWAI 来源锁定及发布 gate，CAN TX 取消一致性与显式 profile 写能力。
2. 硬件在环：CAN 错误/掉线/重复帧、进出 AP、实际灯态、原车控制优先、SmartShift 硬件互锁与恢复。
3. 配置/恢复：损坏槽、断电、部分重置及用户诊断；旧测试归档、剩余相应功能补齐。
4. 再确认实车适配范围。当前候选只适合代码评审和隔离验证；按钮配置在正常构建可用，但不承诺强制点亮或道路可靠性。


## 4.14 candidate follow-up

- TWAI: current patch has 38 reviewed hunks; its SHA-256 is pinned in both
  verifier and source manifest. Exact reverse reconstruction of upstream
  and existing ABI/ELF/MAP verification are retained. Native driver tests
  now match the actual lite source rather than the removed checkpoint.
- BODY switch contention: shared serialized admission with a door gesture
  lease, epoch reset and final template checks. Existing hardware queues
  and other ECUs are not governed by this software arbiter.
- AP headlight: shared native-confirmed feedback policy for both input types;
  no replay against an OEM dim. Stale/fault/AP loss cancels.
- Brake: full enumerations, independent native lamp evidence, dual freshness
  and agreement; deep-press physical calibration is still open.
- Build and physical validation remain separate acceptance gates.
