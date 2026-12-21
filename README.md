<div align="center">
  <img src="docs/img/hero.png" alt="Bonsai GTD for M5Stack Cardputer ADV" width="100%">
</div>

# 🌳 Bonsai GTD · 📟 M5Stack Cardputer ADV / Cardputer v1.1

> 🪴 **Palm OS 的 Bonsai 大纲树，住进了 240×135 的口袋里，还顺手背了个 Obsidian 知识库。**
> ESP32-S3FN8 没有 PSRAM、只有 512KB SRAM？没关系 —— 中文拼音输入法、4 档字号字库、5 套主题 × 明暗、AI 流式对话、**Obsidian 知识库导入 + 设备端检索增强问答（RAG）**、JSON 掉电保存，全给它栽进去了，还留了约 **158KB** 空闲堆当私房钱 💰🌱

<p align="center">
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/License-MIT-5F7F6C.svg"></a>
  <img alt="Platform: M5Stack Cardputer ADV / v1.1" src="https://img.shields.io/badge/Platform-Cardputer%20ADV%20%7C%20v1.1-2C5C50.svg">
  <img alt="Chip: ESP32-S3FN8" src="https://img.shields.io/badge/Chip-ESP32--S3FN8%20%C2%B7%208MB%20Flash%20%C2%B7%20No%20PSRAM-0A8FA6.svg">
  <img alt="UI: LVGL 9.4 240x135" src="https://img.shields.io/badge/UI-LVGL%209.4%20%C2%B7%20240%C3%97135-2451E6.svg">
  <img alt="ESP-IDF: 5.4.2" src="https://img.shields.io/badge/ESP--IDF-5.4.2-E0468A.svg">
  <a href="https://github.com/sipjjeo/bonsai-gtd-adv/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/sipjjeo/bonsai-gtd-adv?color=B87057"></a>
</p>

<p align="center">
  <b>中文</b> · <a href="#-english-tldr">English TL;DR</a>
</p>

---

## 📦 最新固件（GitHub Release · v1.1.0 双板齐发 🎁）

| 文件 | 适合谁 | 干嘛用的 | 烧哪儿 |
|---|---|---|---|
| ⭐ `bonsai-gtd-cardputer-v11-full.bin` | 📟 **初代 Cardputer v1.0 / v1.1** | **合并镜像**（bootloader + 分区表 + app），3,742,144 B，懒人直刷 | `0x0` |
| `bonsai-gtd-cardputer-v11-app.bin` | 📟 初代 Cardputer v1.0 / v1.1 | 只更新 app（保留现有 bootloader / 分区表），3,676,608 B | `0x10000` |
| ⭐ `bonsai-gtd-adv-v1.1.0-full.bin` | 🎮 **Cardputer ADV** | **合并镜像**（bootloader + 分区表 + app），3,759,104 B，M5Burner / 懒人直刷 | `0x0` |
| `bonsai-gtd-adv-v1.1.0-app.bin` | 🎮 **Cardputer ADV** | 只更新 app（v1.1.0 知识库版），3,693,568 B | `0x10000` |
| `SHA256SUMS` | 全部 | 校验和，刷前对一眼保平安 🧾 | — |

下载地址：[Releases 最新版](https://github.com/sipjjeo/bonsai-gtd-adv/releases/latest) 🚀

> 🧭 **别看错板子！** 初代 Cardputer 和 ADV 屏幕同款（ST7789V2 240×135）、电池同脚（GPIO10），唯独**键盘不一样**：ADV 走 I2C 的 TCA8418，初代是 3×7 GPIO 扫描矩阵（74HC138，OUT 8/9/11 → IN 13/15/3/4/5/6/7）。刷错板子 = 按键全灭 😵，选文件前先摸摸机身丝印。

### 🔥 一键烧录（推荐）

```bash
# 📟 初代 Cardputer v1.0 / v1.1 —— 合并镜像 0x0 直刷（推荐）
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x0 bonsai-gtd-cardputer-v11-full.bin

# 📟 初代 Cardputer v1.0 / v1.1 —— 或者只更 app（保留 bootloader / 分区表）
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x10000 bonsai-gtd-cardputer-v11-app.bin

# 🎮 Cardputer ADV —— 合并镜像 0x0 直刷（M5Burner 也是用这个）
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x0 bonsai-gtd-adv-v1.1.0-full.bin

# 🎮 Cardputer ADV —— 或者只更 app（保留 bootloader / 分区表）
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x10000 bonsai-gtd-adv-v1.1.0-app.bin
```

Windows 举例：`-p COM8`；Linux 举例：`/dev/ttyACM0`。刷完按一下机身 RST（或用 esptool 的 `--after hard_reset`），屏幕亮起 **主页三卡片 Hub（○ 任务 / ■ 知识 / ● AI）**，任务卡片里已经躺好 9 条装修主题的演示数据 🏠✨

> 💡 想回到出厂状态？先 `esptool --chip esp32s3 -p <PORT> erase_flash`，再刷 `full.bin`，首次启动会自动重新种下演示数据。
> 如果 App 正在运行导致进不了下载模式：按住 **BtnG0 + BtnRST** 再松开 BtnRST。
> 📟 **初代 Cardputer v1.1 特有**：键位和 ADV 完全一致 —— `;` `,` `.` `/` 直接就是上/左/下/右，`` ` `` 返回，Backspace 返回，Enter 确认，不需要 Fn 组合键；"关于"页顶栏会显示 `V1.1`。

### 🧩 拆分烧录

```bash
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash \
  --flash_mode dio --flash_freq 80m --flash_size 8MB \
  0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 bonsai-gtd-cardputer-v11-app.bin
```

---

## 🎨 UI 长啥样？

> 🔁 **v1.1 起主页改版**：启动直接进 **三卡片 Hub**（○ 任务 / ■ 知识 / ● AI），左右键或 `,` `.` 在卡片间移动，`Enter` 进入；**知识库升为一等公民**：知识库列表（●/○ 启停态 + 文件夹/体积）、阅读（自动滚动、进度百分比）、编辑（拼音输入 + 末尾追加 + 退格）、导入（Wi-Fi 网页地址 / USB 串口命令提示）四屏；设置变成 7 行（新增「知识库 开 · N 篇」总开关）。旧版 5 屏改用无 Fn 直接键位，背光 100% 常亮、整屏单缓冲防闪烁。下文示意图为 v1.0 重绘版，最新真机抓屏见 Release 资产。
>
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

- **主页 Hub + 4 屏任务流 + 知识库 4 屏**：启动进三卡片主页（任务 / 知识 / AI）；任务仍是大纲 / 详情 / 编辑 / AI 对话 / 设置 7 行；知识库有列表 / 阅读 / 编辑 / 导入 4 屏；另有关于、AI 配置、文本输入辅助页（旧的主菜单已移除，主页就是菜单）。
- **大纲式 GTD**：待办 / 任务 / 项目 / 备注 4 种类型，优先级 无/高/中/低，状态 待办/进行中/等待/已完成，到期日、进度、分类标签（`#家装饰` 这种）、备注；6 个视图（全部 / 未完成 / 下一步 / 等待中 / 项目 / 本周到期）`Tab` 循环；父条目折叠、派生进度。
- **原地编辑**：`Z/C` 切类型、优先级、到期日 ±1 天（当天再减清除）、进度 ±5%；`Esc` 保存，新建后直接跳详情；`DEL` 删除（连同子项，toast「已删除」）。
- **精简拼音输入法**：
  - 📚 词库 `main/assets/pinyin.bin`（135,039 B，PYNB v1）：单字 **4,082**（GB2312 一级字）+ 高频词 **6,571**（2–4 字），6,392 个 key / 402 个音节，每 key 最多 6 候选；
  - ⌨️ `Ctrl+Space` 中/英切换，空格上屏首候选，`1–5` 选词，`,` `.` 翻页（也支持 F/X），`Esc` 退出文本模式；
  - ✏️ 标题/备注输入框自带「拼音 → 中文」组字条，`zhengli` → `1 整理` 实测可用。
- **中文字库**：Noto Sans CJK SC 子集（约 3,900 字形：ASCII + 符号 + GB2312 一级字 + 全角标点），10 / 11 / 12 / 14 px 四档 4bpp 抗锯齿字体，设置页即时切换全局字号。
- **单文件 JSON 存储**：`/data/bonsai.json`，FATFS + wear_leveling 分区（2.875MB）；条目、视图、设置、对话记录全在一个文件；写临时文件再 rename 的原子写；首次启动自动种子 9 条演示数据。
- **AI 流式对话 + 知识库 RAG**：OpenAI 兼容 `POST /chat/completions`（SSE `stream:true`），支持 HTTPS（内置 CA bundle）或局域网 HTTP；后台 FreeRTOS 任务 + 互斥锁，生成时 UI 不卡；`Esc` 取消；上下文 = 最近 6 条消息 + GTD 大纲摘要（挂知识库时摘要压到 900 字节，把预算让给笔记片段）。
- **📚 Obsidian 知识库**（`/data/kb/`）：
  - 导入：**Wi-Fi 网页**（知识库页按 `I`，同一局域网浏览器开 `http://<设备IP>:8080`，选整个 Obsidian 库文件夹或多选 `.md`，保留嵌套目录与相对路径）或 **USB 串口**（`python tools/kb_import.py COM6 <库目录>`，零依赖只需 pyserial）；只收 `.md/.markdown/.txt`，自动跳过 `.obsidian`/`.trash` 等隐藏目录、图片附件、空文件与 >48KB 文件；上限 300 篇 / 单篇 48KB / 总量 1.6MB，保留相对路径最多 5 层子目录。
  - 设备端操作：列表 `Enter` 读、`E` 改、`T` 启停（停用笔记不进 AI 上下文，存 `/data/kb_disabled.txt`）、`D` 连按两次删除、`N` 新建笔记、`I` 进入导入页（显示 Wi-Fi 网页地址或未联网提示与 USB 命令）。
  - Markdown 渲染：去 YAML frontmatter（`title:` 优先做标题）、取首个 `#` 标题，任务列表 `- [ ]`→`□`、`- [x]`→`■`，`[[链接|别名]]` 转成可读文本，`![[图]]`→`[图:x]`，去强调/代码标记符号，去表格分隔线，保留段落换行。
  - 检索：问题分词（英文词 + 连续中文 bigram，去停用词），单遍扫描所有启用笔记、切块打分（词频 + 标题/路径加权），取 ≤4 块、总量 ≤3000 字节，附「知识库目录 + 必须严格依据片段作答 + 无命中答复“知识库中没有找到相关内容” + 标注（来源：笔记标题）」规则拼进 system prompt；AI 页顶栏显示 `KB N篇` / `KB 空` / `KB 关`，`Ctrl+K` 全局切换知识库上下文开关（Toast 提示），命中时对话流里显示 `· 知识库：引用 N 篇（标题…）`。
  - 设备端可编辑上限 8KB（超出提示改用电脑/网页导入）；编辑仅支持末尾追加、退格、拼音输入与 `Enter` 换行，`` ` `` 保存返回。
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

> 💡 Cardputer ADV 原生键盘没有方向键：**不需要按 Fn**，非输入态下直接把 `` ` `` 当 Esc、`;` `.` 当上/下、`,` `/` 当左/右（列表中 `F/X/Z/C` 或 `Shift+,/.` 等旧习惯已全部让位给直接键位）。`Backspace` 在列表页/子页面返回上一级，主页的返回即退出。

| 场景 | 按键 |
|---|---|
| 任意页 | `Ctrl+Space` 切中/英输入法 · `Ctrl+K` 开/关 AI 知识库上下文（Toast 提示） |
| 主页 Hub | `,` `/` 或 `;` `.` 在三张卡片间循环 · `Enter` 进入选中卡片 · 快捷字母 `T` 任务 · `K` 知识库 · `A` AI · `N` 新建任务 · `S` 设置 · `H` 关于 |
| 任务大纲列表 | `;/.` 上/下选择 · `Enter` 详情 · `N` 新建 · `E` 编辑 · `Tab` 切视图 · `Z/C` 折叠/展开（或 `Space`/左右）· `D` 删除 · `` ` `` 或 `Backspace` 回主页 |
| 任务详情 | `;/.` 选字段 · `< >`（Shift+,/.）或 `Z/C` 调整 · `Enter`/`E` 编辑 · `` ` `` 返回 |
| 任务编辑 | `;/.` 选字段 · `Enter` 进入文本输入 · `` ` `` 保存 · `Ctrl+Space` 拼音 |
| 文本输入 | 直接打字 · `Ctrl+Space` 或 `Tab` 切拼音 · `空格` 上屏首候选 · `1–5` 选词 · `,` `.` 翻页 · `Enter` 完成/换行 · `` ` `` 退出/保存 |
| 知识库列表 | `;/.` 选择 · `Enter` 阅读 · `E` 编辑 · `T` 启停 · `D` 按两次删除 · `N` 新建 · `I` 导入 · `` ` `` 回主页 |
| 知识库阅读 | `;/.` 上下滚动 36px · `,` `/` 左右翻 78px · `Enter`/`E` 编辑 · `T` 启停 · `D` 两次删除 · `` ` `` 返回列表 |
| 知识库编辑 | 直接打字（拼音候选条在底部）· `Enter` 换行 · `Backspace` 删字 · `` ` `` 保存并返回阅读页 |
| 知识库导入 | 联网时显示 `http://<IP>:8080` 上传页地址，上传后自动刷新篇数；未联网时提示先配 Wi-Fi 或走 USB 串口 · `` ` `` 返回列表 |
| AI 助手 | 直接打字 · `Enter` 发送 · `;/.` 滚动历史（草稿为空时）· `Esc` 取消生成/返回主页 · 顶栏 `KB N篇` 状态 |
| 设置（7 行） | `;/.` 选行（主题/明暗/字号/输入法/Wi-Fi/AI API/知识库）· `,` `/` 或 `< >` 调整 · `Enter` 切换/进入 · `` ` `` 回主页；「知识库」行 = 开/关 + 启用篇数 `›` |
| 关于页 | `` ` ``/`Enter`/`Backspace` 回主页 |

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
│   ├── app.cpp          UI 状态机：13 个界面（主页 Hub / 任务 4 屏 / AI / 设置 7 行 / 知识库 4 屏 / 关于 / AI 配置 / 输入）、按键分发、diag 控制台
│   ├── kb.cpp / kb.h    Obsidian 知识库：扫描/读写/启停/新建/删除、Markdown → 纯文本、CJK bigram + 英文词检索、RAG 上下文拼装
│   ├── kb_http.cpp/.h   Wi-Fi 知识库导入网页（GET `/`，POST `/api/put?p=<相对路径>`，流式写 `.kbtmp` 再原子改名）
│   ├── ai.cpp / ai.h    Wi-Fi STA + mbedTLS + OpenAI 兼容 SSE 流式对话（后台任务），`ai_net_ip()` 供导入页显示 IP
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
├── tools/kb_import.py   USB 串口批量导入 Obsidian 库（需 pip install pyserial；--list 列出设备笔记，--query 试检索，--dry-run 预览）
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

### 📟 初代 Cardputer v1.1 固件（同一套源码，换一个键盘驱动）

Cardputer v1.0 / v1.1 与 Cardputer ADV 屏幕完全同款（ST7789V2 240×135，SPI：SCLK 36 / MOSI 35 / DC 34 / CS 37 / RST 33 / BL 38）、电池 ADC 同为 GPIO10，**唯一硬件差异是键盘**：ADV 用 I2C 的 TCA8418 控制器，初代 Cardputer 是 3×7 GPIO 扫描矩阵（74HC138：选择线 GPIO 8/9/11，读回线 GPIO 13/15/3/4/5/6/7，内上拉低有效）。

工程用 CMake 变量 `KB_BOARD` 选择键盘驱动（默认 `adv`，输出文件名不变，不会影响 ADV 构建）：

```bash
# 初代 Cardputer v1.0 / v1.1：建议单独一个 build 目录，避免和 ADV 构建产物混在一起
idf.py -B build_v11 -DKB_BOARD=v11 set-target esp32s3
idf.py -B build_v11 -DKB_BOARD=v11 build
# 合并镜像（0x0 直刷，和 ADV 一样）
python -m esptool --chip esp32s3 merge_bin -o build_v11/bonsai_v11_full.bin \
  --flash_mode dio --flash_freq 80m --flash_size 8MB \
  0x0 build_v11/bootloader/bootloader.bin \
  0x8000 build_v11/partition_table/partition-table.bin \
  0x10000 build_v11/bonsaigt_adv.bin
```

- `KB_BOARD=v11` 时编译 `main/kbd_matrix.c`（IO 矩阵扫描），并在“关于”页顶栏显示 `V1.1`；默认 `adv` 仍编译 `main/kbd.c`（TCA8418）。
- 键位布局与 ADV 的 4×14 矩阵完全相同：直接按 `;` `,` `.` `/` 就是上/左/下/右，`` ` `` 是返回/Esc，Backspace 返回，Enter 确认，不需要 Fn 组合键。
- 刷写地址与 ADV 固件相同（app 在 `0x10000`），但**两者硬件键盘不同，请不要把 ADV 的 bin 刷进初代 Cardputer，反之亦然**。


- 📏 当前 app 镜像：2,502,464 B（含知识库与导入网页），factory 5MB 分区占约 48%。
- 🧪 可选：`main/app.cpp` 里留了 USB 串口 diag 控制台（`k <sym> [mods]` 注入按键、`shot` 导出 240×135 渲染缓冲十六进制、`state` 打印界面状态、`rebuild` 重绘），方便无真机手测时做自动巡检；量产可删掉 `app_loop_once()` 开头的 `diag_poll()` 调用。

---

## 🧠 内存/体积账本（实测）

| 项目 | 数值 |
|---|---|
| 芯片 | ESP32-S3FN8 · 8MB Flash · 512KB SRAM · **无 PSRAM** |
| app 镜像 | 2,502,464 B（factory 5MB 分区占用约 48%） |
| 合并镜像 | 2,568,000 B（sha256 `4f4ed03e…7507346`） |
| 开机空闲堆 | ≈ 157,600 B（`heap_min` ≈ 157,400 B；另开 httpd/AI 任务时临时再占栈） |
| 知识库上限 | 300 篇 · 单篇 48KB（设备端可编辑 ≤8KB）· 总量 1.6MB · 嵌套 ≤5 层 · 检索片段 ≤3000 字节 |
| 拼音词库 | 135,039 B（4,082 单字 + 6,571 词） |
| 中文字库 | 4 档 × ~3,900 字形 × 4bpp |

---

## 🗺️ 已知坑 & 路线图

- 🖥️ **真机屏色/方向**：截图来自固件的 LVGL 渲染缓冲；面板 `MADCTL 0x6C` / `RAMCTRL 0xC8` 的最终观感请以肉眼为准，若偏色可把 `main/display.c` 的 `RAMCTRL` 改回 M5GFX 原值 `0xC0` 试试。
- 🤖 **AI 实测范围**：流式对话、未配置 Wi-Fi / 未连接分支、配置掩码输入已跑通；知识库 RAG 已在本机 mock OpenAI SSE 端点上验证：设备发出的 system prompt 含检索片段与作答规则，回答按片段流式上屏并标注「知识库：引用 N 篇（标题）」；真实在线 LLM 回复仍需自备 Wi-Fi 与 API Key 后体验。
- 📚 **知识库导入**：Wi-Fi 网页上传（GET 首页 / POST 保存 / 越权路径与隐藏目录 400 / 空文件 413 / 同名覆盖）与 USB 串口导入、设备端阅读/编辑保存/新建/启停/两次确认删除均已真机验证；仅支持 `.md/.markdown/.txt`，图片附件不进设备。
- ⌨️ **串口重连**：USB-Serial-JTAG 打开串口会触发复位（正常现象），批量导入脚本按行协议逐篇 ACK，无需按键配合。
- 📶 **Wi-Fi 连接**：部分 AP 首次认证可能重试 10–20 秒才拿到 IP，导入页联网后会立即自动启动 8080 端口服务。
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

- 🌳 Boot-to home hub (Tasks / Knowledge / AI cards) · outline list / detail / in-place editor · streaming AI chat · 7-row settings
- 📚 **Obsidian knowledge base**: import a vault over Wi-Fi (web page at `http://<device-ip>:8080`) or USB serial (`tools/kb_import.py`), browse / edit / enable / delete / create notes on device, and AI answers are grounded in retrieved note fragments (RAG, ≤3000 B, citations by note title; `Ctrl+K` toggles KB context)
- 🉑 Trimmed Pinyin IME (4,082 GB2312 L1 chars + 6,571 phrases, ≤6 candidates per key), Ctrl+Space EN/ZH toggle
- 🔤 4 font sizes (10/11/12/14 px) · 🎨 5 themes × light/dark/auto
- 💾 Single-file JSON store on a wear-levelled FATFS partition (`/data/bonsai.json`), auto-seeded with 9 demo items
- 🤖 OpenAI-compatible streaming (`/chat/completions`, SSE) over HTTPS or LAN HTTP, runs in a background task; friendly hints when Wi-Fi or API key is missing
- 📦 Flash prebuilt firmware from [Releases](https://github.com/sipjjeo/bonsai-gtd-adv/releases/latest) at `0x0`, or build with ESP-IDF 5.4.x (`idf.py build`)

UI images in `docs/img/` are faithful redraws of the 240×135 layout (not live photos). MIT licensed. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for LVGL / Rime / Noto Sans CJK.
