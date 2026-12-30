# FlipTimer · 翻转多面计时器

> 转一下，就开始专注 —— 基于 **Seeed Studio reTerminal Sticky**（3.97" 触控电子纸）的纯离线磁吸多面计时器。

![FlipTimer 概念封面](./assets/cover.jpg)

## 实拍展示

| 横屏吸附机箱（`专注 19:07`） | 计时中旋转为竖屏（`18:54` 不清零） |
| :---: | :---: |
| ![横屏实拍](./assets/real-landscape.jpg) | ![竖屏实拍](./assets/real-portrait.jpg) |

![四面形态与皮肤概念图](./assets/4-sides.jpg)

## 项目简介

`FlipTimer` 是一款专为 **reTerminal Sticky** 打造的纯离线桌面/冰箱/机箱计时器，利用机身内置 6 轴陀螺仪（`LSM6DS3TR-C`）识别 4 个放置朝向：**将设备旋转到哪一面，就自动切换成对应的倒计时模式**，并同步旋转电子纸画面方向。无需 Wi-Fi、无需账号、无需任何 API Key，刷入固件即可开箱使用。

- **参赛赛事**：Seeed AI 造物大赛（CodeCraft Hub，2026–2027）
- **参赛版本**：[`v1.0.0-contest`](https://github.com/zwandlp/fliptimer-sticky/releases/tag/v1.0.0-contest)
- **开源仓库**：https://github.com/zwandlp/fliptimer-sticky
- **演示视频**：`<拍摄上传后填入 B站 / 视频链接>`

---

## 核心特性

- **四面翻转切换 + 6 大场景预设库**（带 0.8s 姿态防抖与专属矢量小图标；支持任意绑定与 **NVS 断电记忆自定义时长 1–180 分钟**）：
  - 默认四面：`0°` **专注**（`25:00`） / `90°` **休息**（`05:00`） / `180°` **冲煮**（`03:00`） / `270°` **拉伸**（`10:00`）
  - 扩展预设：**用餐**（默认 `20:00`）、**会议**（默认 `30:00`）—— 可绑定到任意物理朝向
- **计时中防误重置**：待机/暂停/结束态翻转自动切换场景；**计时进行中翻转仅旋转画面方向，绝不误清零进度**（见上方横/竖屏实拍）。
- **3 套大号数字皮肤**（点击顶部按钮切换，NVS 断电记忆）：
  - **`翻页`**：复古机械翻页钟（圆角双卡 + 中间白折缝 + 铰链缺口）
  - **`极简`**：工业标准 DIN 等宽粗体（`Bahnschrift`），跳秒不晃动
  - **`衬线`**：杂志纸感衬线体（`Times New Roman Bold`），齐线高级
- **真·全局反显（`反` 按钮）**：一键切换黑底白字 / 白底黑字（NVS 断电记忆），适配各种桌面与光线环境。
- **首次开机引导页 + 顶部 `[ ? ]` 帮助**：第一次开机自动展示操作指南，可选择 **`不再开机显示`**，之后随时点 `?` 重新呼出（计时在后台照常运行）。
- **实用墨水屏细节**：印刷风 1-bit 网点伪灰阶进度条（含 25%/50%/75% 刻度线）、最后 60 秒 **`收尾中`** 双框提示、一键静音（`音`/`静`）、累计完成次数打卡、`SHT40` 温湿度、`BQ27220` 电量及低电 `!` 警示、双屏驱动自动识别（`SSD1677`/`SSD2677`）。
- **纯离线零门槛**：无云端依赖、无密钥配置、不收集任何隐私数据。

---

## 硬件清单（BOM）

| 物料名称 | 型号 / 规格 | 数量 | 备注 |
| :--- | :--- | :---: | :--- |
| 主设备 | Seeed Studio **reTerminal Sticky**（3.97" 墨水屏 / ESP32-S3） | 1 | 板载 750mAh 电池、磁吸背壳与全部传感器 |
| 数据线 | USB-C 数据线（支持数据传输，非仅充电） | 1 | 用于烧录固件与充电 |

> **接线说明**：本项目完全使用 reTerminal Sticky 板载集成外设，**无需任何外部接线或焊接**。

---

## 目录结构

```text
fliptimer-sticky/
├── CMakeLists.txt           # 引用同级 ../OSHW-reTerminal-Sticky/examples/esp-idf/components
├── sdkconfig.defaults       # ESP32-S3 / 32MB Flash / 8MB Octal PSRAM 默认配置
├── main/                    # 应用源码（ft_* 为原创业务逻辑；board/devices/ui 复用官方驱动）
│   ├── main.cpp             # 主状态机与事件循环
│   ├── ft_ui.{h,cpp}        # 4 向旋转画布、3 套皮肤、引导页、反显与网点进度条
│   ├── ft_zh_font.h         # 裁剪后的中文字库点阵
│   ├── ft_imu.{h,cpp}       # LSM6DS3TR-C 姿态识别与 0.8s 防抖
│   ├── ft_touch.{h,cpp}     # GT911 触摸与坐标旋转映射
│   ├── ft_buttons.{h,cpp}   # UP / DOWN / OK 按键短按与长按
│   ├── ft_buzzer.{h,cpp}    # PWM 蜂鸣器提示音
│   ├── ft_storage.{h,cpp}   # NVS 持久化配置（断电记忆）
│   └── ft_events.{h,cpp}    # 统一事件队列
├── tools/gen_zh_font.py     # 中文字库生成脚本（Pillow + Windows 字体）
└── assets/                  # 实拍图与概念图
```

---

## 快速上手（两种方式）

### 方式一：直接刷入预编译固件（推荐）

1. 在本仓库 [Releases](https://github.com/zwandlp/fliptimer-sticky/releases/tag/v1.0.0-contest) 下载合并固件 **`FlipTimer-v1.0.0-contest.bin`**（偏移地址 `0x0`，全量擦除写入）。
   - 文件大小：`478,272` 字节
   - SHA-256：`148CDE1B98492D24E5C356EB1EE02F3579EA7986BEC75F8FA14C71331620DAE2`
2. 用支持数据传输的 USB-C 数据线将 reTerminal Sticky 连接到电脑。
3. 在 CodeCraft Hub 项目页点击 **Flash firmware**（`0x0`，勾选全量擦除 `full_flash`），或使用 `esptool` 刷入：
   ```bash
   esptool.py --chip esp32s3 --port <你的串口号> --baud 921600 erase_flash
   esptool.py --chip esp32s3 --port <你的串口号> --baud 921600 write_flash 0x0 FlipTimer-v1.0.0-contest.bin
   ```
4. 刷写完成后设备自动重启，即可翻转体验。

### 方式二：从源码编译（ESP-IDF v5.4.5）

本项目的 `CMakeLists.txt` 直接复用上游仓库的板级组件，请将两个仓库放在**同一级目录**：

```bash
git clone https://github.com/Seeed-Projects/OSHW-reTerminal-Sticky.git
git clone https://github.com/zwandlp/fliptimer-sticky.git
cd fliptimer-sticky
idf.py set-target esp32s3
idf.py build
idf.py -p <你的串口号> flash monitor
```

> **Windows 路径提示**：ESP-IDF 的 CMake / Ninja 在包含中文或空格的路径下可能报错，建议将两个仓库克隆到纯英文路径（例如 `D:\StickyDev\`）。
>
> **安全提醒**：本项目无需配置 Wi-Fi 密码或任何 API Key；若你二次开发添加联网功能，请勿将任何密钥提交到公开仓库。

---

## 原创贡献、AI 辅助说明与开源致谢

- **本项目原创内容**：
  - 基于 `LSM6DS3TR-C` 四朝向姿态识别与防抖逻辑的“翻转多面计时器”交互方案（含计时中旋转防误重置策略）；
  - 适配 3.97" `800×480` 4 级灰阶电子纸的四向旋转 UI、3 套大数字皮肤、真·全局反显、网点进度条、引导页/帮助与 NVS 断电记忆；
  - 面向零基础用户的预编译合并固件与中文复现文档。
- **开发方式说明**：本项目为个人在 AI 编程助手辅助下完成交互设计、代码实现、真机调试与文档撰写，已在真实 reTerminal Sticky 硬件上完成验证。
- **上游依赖与致谢**：`main/board/`、`main/devices/`、`main/ui/`、`main/pin_config.h` 及 `../OSHW-reTerminal-Sticky/examples/esp-idf/components/` 复用自 Seeed Studio 官方开源仓库 [Seeed-Projects/OSHW-reTerminal-Sticky](https://github.com/Seeed-Projects/OSHW-reTerminal-Sticky)（MIT License, Copyright (c) 2026 Seeed Studio）。

---

## 开源协议

本项目采用 **MIT License** 开源（详见 [LICENSE](./LICENSE)），允许自由使用、修改与再分发；其中复用的 Seeed Studio 官方板级驱动与组件保留其原始 MIT 版权声明。
