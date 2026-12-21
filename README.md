<div align="center">
  <img src="docs/img/hero.png" alt="Bonsai GTD for M5Stack Cardputer ADV" width="100%">
</div>

# 🌳 Bonsai GTD · 📟 M5Stack Cardputer ADV

> 🪴 **Palm OS 的 Bonsai 大纲树，住进了 240×135 的口袋里。**
> ESP32-S3FN8 没有 PSRAM、只有 512KB SRAM？没关系 —— 中文拼音输入法、4 档字号字库、5 套主题 × 明暗、AI 流式对话、JSON 掉电保存，全给它栽进去了，还留了约 **210KB** 空闲堆当私房钱 💰🌱

<p align="center">
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/License-MIT-5F7F6C.svg"></a>
  <img alt="Platform: M5Stack Cardputer ADV" src="https://img.shields.io/badge/Platform-Cardputer%20ADV-2C5C50.svg">
  <img alt="Chip: ESP32-S3FN8" src="https://img.shields.io/badge/Chip-ESP32--S3FN8%20%C2%B7%208MB%20Flash%20%C2%B7%20No%20PSRAM-0A8FA6.svg">
  <img alt="UI: LVGL 9.4 240x135" src="https://img.shields.io/badge/UI-LVGL%209.4%20%C2%B7%20240%C3%97135-2451E6.svg">
  <img alt="ESP-IDF: 5.4.2" src="https://img.shields.io/badge/ESP--IDF-5.4.2-E0468A.svg">
  <a href="https://github.com/sipjjeo/bonsai-gtd-adv/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/sipjjeo/bonsai-gtd-adv?color=B87057"></a>
</p>

<p align="center">
  <b>中文</b> · <a href="#-english-tldr">English TL;DR</a>
</p>

---

## 📦 最新固件（GitHub Release）

| 文件 | 干嘛用的 | 烧哪儿 |
|---|---|---|
| ⭐ `bonsai-gtd-adv-v1.0.0-full.bin` | **合并镜像**（bootloader + 分区表 + app），懒人直刷 | `0x0` |
| `bonsai-gtd-adv-v1.0.0-app.bin` | 只更新 app（保留现有 bootloader / 分区表） | `0x10000` |
| `bootloader.bin` / `partition-table.bin` | 拆开刷时用 | `0x0` / `0x8000` |
| `flash_args.txt` | 拆开刷的地址参数（dio / 80MHz / 8MB） | — |
| `SHA256SUMS` | 校验和，刷前对一眼保平安 🧾 | — |
| `bonsai-gtd-adv-1.0.0-src.tar.gz` | 源码快照（tag `v1.0.0`，不含 LVGL 组件） | — |

下载地址：[Releases 最新版](https://github.com/sipjjeo/bonsai-gtd-adv/releases/latest) 🚀

### 🔥 一键烧录（推荐）

```bash
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x0 bonsai-gtd-adv-v1.0.0-full.bin
```

Windows 举例：`-p COM8`；Linux 举例：`/dev/ttyACM0`。刷完按一下机身 RST（或用 esptool 的 `--after hard_reset`），屏幕亮起 **大纲列表**，里面已经躺好 9 条装修主题的演示数据 🏠✨

> 💡 想回到出厂状态？先 `esptool --chip esp32s3 -p <PORT> erase_flash`，再刷 `full.bin`，首次启动会自动重新种下演示数据。
> 如果 App 正在运行导致进不了下载模式：按住 **BtnG0 + BtnRST** 再松开 BtnRST。

### 🧩 拆分烧录

```bash
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash \
  --flash_mode dio --flash_freq 80m --flash_size 8MB \
  0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 bonsai-gtd-adv-v1.0.0-app.bin
```

---

## 🎨 UI 长啥样？

> 📝 下面 5 张是**界面示意图**：按固件实际使用的 240×135 坐标（`main/app.cpp`）和 `main/theme.cpp` 里的色板 1:1 重绘，放大 3 倍展示，不是真机屏摄（真机抓屏依赖 USB 串口，本仓库暂未附真机照片）。

| 大纲 · 树形列表 | 详情 · 5 个可调字段 |
|---|---|
| ![大纲](docs/img/screen-outline.png) | ![详情](docs/img/screen-detail.png) |
| 展开/折叠、优先级 `!`、到期 meta、完成态灰显；顶栏实时显示 Wi-Fi 与电量 | 类型/优先级/状态/到期日/分类 chips + 备注两行 + 进度条；`Z/C` 原地改进度 |
| **编辑 · 拼音候选栏** | **AI 助手 · 流式对话** |
| ![编辑与拼音](docs/img/screen-edit-ime.png) | ![AI 助手](docs/img/screen-ai.png) |
| 底部 35px 输入法条：`中/英` 胶囊、`zheng'li` 组字、`1 整理` 候选带下划线 | 没配 Wi-Fi 也能先把问题打在草稿里；发送时给出人话提示，草稿不丢 |

<div align="center">
  <img src="docs/img/screen-settings.png" alt="设置页" width="60%">
  <br><sub>设置 · 主题 / 明暗 / 字号 / 输入法 / Wi-Fi / AI API Key，一屏 6 行全塞下 ⚙️</sub>
</div>

### 🎨 5 主题 × 明暗（色值取自 `theme.cpp`）

![五主题明暗色板](docs/img/themes.png)

- 🧊 **北欧 Nordic**：`#FBF9F4` 米白 + `#5F7F6C` 松石绿 / 深色 `#1B1E1C`
- 🏮 **国风 Guofeng**：宣纸青绿 `#F4EEE1` + `#3F7B6B` / 墨夜朱砂 `#14181B`
- 🟦 **现代 Modern**：包豪斯钴蓝 `#2451E6` / 石墨霓虹 `#0F1115`
- 🛰️ **科技 Tech**：冰白天青 `#0A8FA6` / 深空霓虹 `#22D3EE`
- 🌇 **Citypop**：落日粉橙 `#E0468A` + `#F2681C` / 霓虹夜色 `#140F2B`

> 明暗支持 `自动（随时段）`：06:00–17:59 浅色，18:00–05:59 深色。

---

## ✨ 都塞进了啥

- **5 屏主 UI**：大纲 / 详情 / 编辑（含候选栏）/ AI 流式对话 / 设置；外加主菜单、关于、AI 配置、文本输入 4 个辅助页。
- **大纲式 GTD**：待办 / 任务 / 项目 / 备注 4 种类型，优先级 无/高/中/低，状态 待办/进行中/等待/已完成，到期日、进度、分类标签（`#家装饰` 这种）、备注；6 个视图（全部 / 未完成 / 下一步 / 等待中 / 项目 / 本周到期）`Tab` 循环；父条目折叠、派生进度。
- **原地编辑**：`Z/C` 切类型、优先级、到期日 ±1 天（当天再减清除）、进度 ±5%；`Esc` 保存，新建后直接跳详情；`DEL` 删除（连同子项，toast「已删除」）。
- **精简拼音输入法**：
  - 📚 词库 `main/assets/pinyin.bin`（135,039 B，PYNB v1）：单字 **4,082**（GB2312 一级字）+ 高频词 **6,571**（2–4 字），6,392 个 key / 402 个音节，每 key 最多 6 候选；
  - ⌨️ `Ctrl+Space` 中/英切换，空格上屏首候选，`1–5` 选词，`,` `.` 翻页（也支持 F/X），`Esc` 退出文本模式；
  - ✏️ 标题/备注输入框自带「拼音 → 中文」组字条，`zhengli` → `1 整理` 实测可用。
- **中文字库**：Noto Sans CJK SC 子集（约 3,900 字形：ASCII + 符号 + GB2312 一级字 + 全角标点），10 / 11 / 12 / 14 px 四档 4bpp 抗锯齿字体，设置页即时切换全局字号。
- **单文件 JSON 存储**：`/data/bonsai.json`，FATFS + wear_leveling 分区（2.875MB）；条目、视图、设置、对话记录全在一个文件；写临时文件再 rename 的原子写；首次启动自动种子 9 条演示数据。
- **AI 流式对话**：OpenAI 兼容 `POST /chat/completions`（SSE `stream:true`），支持 HTTPS（内置 CA bundle）或局域网 HTTP；后台 FreeRTOS 任务 + 互斥锁，生成时 UI 不卡；`Esc` 取消；上下文 = 最近 6 条消息 + GTD 大纲摘要（截断 1800 字节）。
- **人话错误提示**：HTTPS 地址在未配 Wi-Fi 时提示「未配置 Wi-Fi：请先到 设置 → Wi-Fi 填写名称和密码」，已配但未连上提示「Wi-Fi 未连接：请检查密码/信号，稍候重试」，草稿保留不丢；其余 HTTP / 网络 / API 错误才直接显示原始信息。
- **设备内自检**：开机串口日志 `selftest: dict=ok lookup(zhengli)=ok first=整理` / `selftest: items=9 views=6 chat=0 heap_free≈210620 heap_min≈210588`。

---

## 🚀 首次开机 & 配置

1. 📶 **Wi-Fi**：`Esc` → `设置` → `Wi-Fi`，填 SSID（仅 2.4GHz）→ `Enter` → 填密码（掩码 `••••••`）→ `Enter` 保存并尝试连接，底栏跑马灯 `正在连接 Wi-Fi…`，连上后行尾显示 `✓`。
2. 🤖 **AI**：`设置` → `AI API Key` → `AI 配置`，三行分别是 **API 地址 / 模型 / API Key**（默认 `https://api.minimaxi.com/v1` + `MiniMax-Text-01`，可改任何 OpenAI 兼容端点；Key 留空可用于本地无鉴权服务）。
3. 💬 **聊天**：列表按 `Esc` → 选 `AI 助手` → `Enter`；输入问题 → `Enter` 发送，回复流式上屏，`F/X` 滚动，`Esc` 取消/返回。
4. 💾 所有设置与数据都在 `/data/bonsai.json`，改完即存，掉电不丢。

---

## 🎮 按键速查

> 💡 Cardputer ADV 原生键盘没有独立方向键：`Fn` 组合见「关于」页（`Fn+` ` = Esc、`Fn+;/.` = 上/下、`Fn+,//` = 左/右、`Fn+BS` = Del）。下表在非文本输入场景直接把 `F/X/Z/C` 当方向键用。

| 场景 | 按键 |
|---|---|
| 任意页 | `Ctrl+Space` 切中/英输入法（Toast 提示） |
| 大纲列表 | `F/X` 或 `↑/↓` 选择 · `Enter` 详情 · `N` 新建 · `E` 编辑 · `Tab` 切视图 · `Z/C` 上移/下移 · `Space` 或 `←/→` 折叠/展开 · `DEL` 删除 · `Esc` 菜单 · `?`/`H` 关于 |
| 详情 | `F/X` 选字段 · `Z/C` 或 `←/→` 调整（进度等）· `Enter`/`E` 编辑 · `DEL` 删除 · `Esc` 返回 |
| 编辑 | `F/X` 选字段 · `Z/C` 改类型/优先级/到期 · `Enter` 进入文本输入 · `Esc` 保存 · `DEL` 删除 |
| 文本输入 | 直接打字（英文）· `Ctrl+Space` 切拼音 · 空格上屏首候选 · `1–5` 选词 · `,` `.` 翻页 · `Enter` 完成 · `Esc` 退出文本模式 |
| AI 助手 | `Enter` 发送 · `F/X` 滚动 · `Esc` 取消/返回 |
| 设置 | `F/X` 选行 · `Z/C` 调整 · `Enter` 编辑/进入 · `Esc` 返回 |
| 菜单 | `F/X` 选择 · `Enter` 确定 · `Esc` 返回（AI 助手 / 设置 / 新建任务 / 关于 Bonsai GTD） |

---

## 🧱 硬件与引脚

| 部件 | 接口 / 引脚 |
|---|---|
| 屏 ST7789V2 240×135（1.14"） | SPI3：MOSI 35 · SCLK 36 · CS 37 · DC 34 · RST 33 · BL 38；`MADCTL 0x6C`；`RAMCTRL 0x00,0xC8` |
| 键盘 TCA8418 | I²C0：SDA 8 · SCL 9 · INT 11，地址 `0x34` |
| 电池电量 | ADC1_CH9（GPIO10），仅估算显示（未做充放电标定） |
| USB | 原生 USB-Serial-JTAG（COM 口 / ttyACM），控制台 115200 |

分区表（`partitions.csv`，8MB Flash）：

| 名称 | 类型 | 偏移 | 大小 | 用途 |
|---|---|---|---|---|
| `nvs` | data/nvs | `0x9000` | `0x6000` | Wi-Fi 等 NVS |
| `phy_init` | data/phy | `0xF000` | `0x1000` | PHY 校准 |
| `factory` | app | `0x10000` | `0x500000` | 固件（占 47%，剩 53%） |
| `storage` | data/fat | `0x510000` | `0x2E0000` | `/data/bonsai.json`（FATFS + wear_leveling） |

---

## 🏗️ 工程结构

```
bonsai-gtd-adv/
├── CMakeLists.txt / partitions.csv / sdkconfig.defaults
├── main/
│   ├── app.cpp          UI 状态机：9 个界面、按键分发、diag 控制台（约 1,600 行）
│   ├── ai.cpp / ai.h    Wi-Fi STA + mbedTLS + OpenAI 兼容 SSE 流式对话（后台任务）
│   ├── display.c / .h   ST7789V2 SPI 驱动 + LVGL 显示/输入适配
│   ├── kbd.c / .h       TCA8418 键盘驱动（I²C 扫描 → 键码）
│   ├── store.cpp / .h   JSON 存储（/data/bonsai.json）+ 设置 + 聊天记录 + GTD 摘要
│   ├── dict.cpp / .h    拼音词库加载与查询（pinyin.bin）
│   ├── theme.cpp / .h   5 主题 × 明暗色板 + 时段自动
│   ├── json.cpp / .h    轻量 JSON 解析/序列化（无第三方依赖）
│   ├── util.cpp / .h    时间/日期/UTF-8/文本截断工具
│   ├── lv_conf.h        手写 LVGL 配置（裁剪到 240×135 所需模块）
│   ├── fonts/           font_cn_10/11/12/14.c（lv_font_conv 生成）
│   └── assets/pinyin.bin
├── tools/make_assets.py 生成符号表 + 精简拼音词库（需邻接的 rime-pinyin-simp 数据）
├── build_assets/        symbols_adv.txt、pinyin.bin
├── docs/img/            界面示意图（240×135 重绘 ×3）与五主题色板图
├── docs/RELEASE_NOTES.md
├── THIRD_PARTY_NOTICES.md
└── PUBLISH.md           发布记录（仓库 / Release / 校验和）
```

---

## 🔨 自己编译

需要 **ESP-IDF v5.4.x**（本项目用 v5.4.2 验证，xtensa-esp-elf 14.2.0）与 Python 3.12。LVGL 9.4.0 由组件管理器按 `main/idf_component.yml` 自动拉取（`managed_components/` 不入库）。

```bash
idf.py set-target esp32s3
idf.py build
# 合并镜像（0x0 直刷）
python -m esptool --chip esp32s3 merge_bin -o build/bonsai_adv_full.bin \
  --flash_mode dio --flash_freq 80m --flash_size 8MB \
  0x0 build/bootloader/bootloader.bin \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/bonsaigt_adv.bin
```

`CONFIG_LV_BUILD_EXAMPLES=n` / `CONFIG_LV_BUILD_DEMOS=n` 已写进 `sdkconfig.defaults`；`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y` 提供串口日志与 diag 控制台。

- 📏 当前 app 镜像：`0x255050` 字节（2,445,392 B），factory 5MB 分区剩 53%。
- 🧪 可选：`main/app.cpp` 里留了 USB 串口 diag 控制台（`k <sym> [mods]` 注入按键、`shot` 导出 240×135 渲染缓冲十六进制、`state` 打印界面状态、`rebuild` 重绘），方便无真机手测时做自动巡检；量产可删掉 `app_loop_once()` 开头的 `diag_poll()` 调用。

---

## 🧠 内存/体积账本（实测）

| 项目 | 数值 |
|---|---|
| 芯片 | ESP32-S3FN8 · 8MB Flash · 512KB SRAM · **无 PSRAM** |
| app 镜像 | 2,445,392 B（factory 5MB 分区占用 47%） |
| 合并镜像 | 2,510,928 B（sha256 `ff3a7f73…6160e9e`） |
| 开机空闲堆 | ≈ 210,620 B（`heap_min` ≈ 210,588 B） |
| 拼音词库 | 135,039 B（4,082 单字 + 6,571 词） |
| 中文字库 | 4 档 × ~3,900 字形 × 4bpp |

---

## 🗺️ 已知坑 & 路线图

- 🖥️ **真机屏色/方向**：截图来自固件的 LVGL 渲染缓冲；面板 `MADCTL 0x6C` / `RAMCTRL 0xC8` 的最终观感请以肉眼为准，若偏色可把 `main/display.c` 的 `RAMCTRL` 改回 M5GFX 原值 `0xC0` 试试。
- 🤖 **AI 实测范围**：流式对话、未配置 Wi-Fi / 未连接分支、配置掩码输入已跑通；真实 LLM 回复需自备 Wi-Fi 与 API Key 后体验。
- 🔤 精简拼音按 GB2312 一级字 + Rime 高频词裁剪，生僻字与五笔未包含（完整版在 CardputerZero Linux 版里）。
- 📶 仅 2.4GHz Wi-Fi；🔐 Wi-Fi 密码与 API Key 明文存于本机 `/data/bonsai.json`（不上传任何服务器，但也别把设备借给奇怪的人 😜）。
- 🗓️ 路线图：M5Burner / M5Launcher 上架素材、真机屏摄、OTA、更多词库、自定义视图。

---

## 📄 许可 & 致谢

- 本项目代码：**MIT**（见 [LICENSE](LICENSE)）。
- 第三方：LVGL 9.4.0（MIT）、Rime `pinyin_simp` 词库（Apache-2.0，裁剪后打包）、Noto Sans CJK SC 子集（OFL-1.1）—— 详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
- 灵感来自 Palm OS 时代的 **Bonsai** 大纲软件；硬件资料来自 M5Stack 官方文档与 M5GFX。
- 如果你也把这棵小树种进了你的 Cardputer ADV，欢迎回来报个平安 🌳📟

---

## 🇬🇧 English TL;DR

**Bonsai GTD for M5Stack Cardputer ADV** — a native ESP-IDF v5.4 firmware (ESP32-S3FN8, 8MB flash, 512KB SRAM, **no PSRAM**, 240×135 ST7789V2, TCA8418 keyboard) that puts a Palm-OS-Bonsai-style outline GTD into your pocket:

- 🌳 Outline list / detail / in-place editor / streaming AI chat / settings (5 main screens + 4 helper screens)
- 🉑 Trimmed Pinyin IME (4,082 GB2312 L1 chars + 6,571 phrases, ≤6 candidates per key), Ctrl+Space EN/ZH toggle
- 🔤 4 font sizes (10/11/12/14 px) · 🎨 5 themes × light/dark/auto
- 💾 Single-file JSON store on a wear-levelled FATFS partition (`/data/bonsai.json`), auto-seeded with 9 demo items
- 🤖 OpenAI-compatible streaming (`/chat/completions`, SSE) over HTTPS or LAN HTTP, runs in a background task; friendly hints when Wi-Fi or API key is missing
- 📦 Flash prebuilt firmware from [Releases](https://github.com/sipjjeo/bonsai-gtd-adv/releases/latest) at `0x0`, or build with ESP-IDF 5.4.x (`idf.py build`)

UI images in `docs/img/` are faithful redraws of the 240×135 layout (not live photos). MIT licensed. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for LVGL / Rime / Noto Sans CJK.
