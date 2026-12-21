# 🌳📟 Bonsai GTD for Cardputer ADV / Cardputer v1.1 — v1.1.0 知识库版（2026-12-21 发布）

## 📦 本版固件（双板齐发 🎁）

| 文件 | 适合谁 | 说明 | 烧录地址 |
|---|---|---|---|
| ⭐ `bonsai-gtd-cardputer-v11-full.bin` | 📟 **初代 Cardputer v1.0 / v1.1** | **合并镜像**（bootloader + 分区表 + app），3,742,144 B | `0x0` |
| `bonsai-gtd-cardputer-v11-app.bin` | 📟 初代 Cardputer v1.0 / v1.1 | 仅 app，3,676,608 B | `0x10000` |
| ⭐ `bonsai-gtd-adv-v1.1.0-full.bin` | 🎮 **Cardputer ADV** | **合并镜像**（bootloader + 分区表 + app），3,759,104 B，M5Burner / 懒人直刷 | `0x0` |
| `bonsai-gtd-adv-v1.1.0-app.bin` | 🎮 **Cardputer ADV** | 仅 app，3,693,568 B（沿用 v1.0.x 的 bootloader / 分区表） | `0x10000` |
| `SHA256SUMS` | 全部 | SHA-256 校验和 | — |

> 🧭 **别看错板子！** 两块板屏幕同款（ST7789V2 240×135）、电池同脚，唯独键盘不同：ADV 是 I2C 的 TCA8418（`kbd.c`），初代是 GPIO 扫矩阵（`kbd_matrix.c`）。刷错板子 = 按键全灭 😵。

### 🔥 烧录速查

```bash
# 初代 Cardputer v1.0 / v1.1 —— 合并镜像 0x0 直刷（推荐）
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x0 bonsai-gtd-cardputer-v11-full.bin
# 初代 Cardputer v1.0 / v1.1 —— 或只更 app
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x10000 bonsai-gtd-cardputer-v11-app.bin
# Cardputer ADV —— 合并镜像 0x0 直刷（M5Burner 用这个）
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x0 bonsai-gtd-adv-v1.1.0-full.bin
# Cardputer ADV —— 或只更 app
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x10000 bonsai-gtd-adv-v1.1.0-app.bin
```

### 📟 v1.1.0 新增：初代 Cardputer v1.1 移植

- ⌨️ **新键盘驱动 `main/kbd_matrix.c`**：照 M5Cardputer 官方库的 3×7 IO 矩阵扫描（OUT 8/9/11 → 74HC138，读回 IN 13/15/3/4/5/6/7 内上拉低有效；8 相 × 7 线 → 4×14 键位表），Shift / Fn 修饰键、按下/释放逻辑与 ADV 完全一致
- 🔘 **无 Fn 直接键位原样保留**：`;` `,` `.` `/` 直接就是上/左/下/右，`` ` `` 返回，Backspace 返回，Enter 确认，不用 Fn 组合键
- 🧩 **一份源码两块板**：CMake 变量 `KB_BOARD` 选择键盘驱动（默认 `adv` 编 `kbd.c`，`-DKB_BOARD=v11` 编 `kbd_matrix.c`），"关于"页顶栏显示 `V1.1`，ADV 构建不受影响
- 🧪 **真机验证（2026-12-21）**：合并镜像经 COM3 刷入初代 Cardputer（ESP32-S3 8MB），`Hash of data verified`；启动日志 `Bonsai GTD (Cardputer v1.1) starting` → `ST7789V2 240x135 initialized` → `kbd: Cardputer v1.1 IO-matrix keyboard ready (OUT=8/9/11 IN=13/15/3/4/5/6/7)` → `selftest: heap_free=161120`

SHA-256 校验：
- `bonsai-gtd-cardputer-v11-full.bin` → `c97295a834efe7c28a4374a50464f93d034f0f1ddb8ad74b9ce24b117ed08b79`
- `bonsai-gtd-cardputer-v11-app.bin` → `ca1a5c8dbc227063e6d76abc8018753894e55b9c48a21b3a1fbb0d774b9d6f63`
- `bonsai-gtd-adv-v1.1.0-full.bin` → `69ce82bb219ebfbe72141ad102ba3cdb83e4f1cfb465acff2294660f860b7ac9`
- `bonsai-gtd-adv-v1.1.0-app.bin` → `53aff6aae59ec3b8e02d34be10d4d4a0a50d6940471190ce8b56902643f7176c`

---


> 📚 **盆景树长出一颗知识脑袋！** 这一版把 Obsidian 库整棵搬进 240×135 小屏：Wi-Fi 网页拖库、USB 串口喂库、设备上读/改/启停/删/新建，AI 问答先查笔记再开口，句末还得乖乖写「（来源：笔记标题）」。

## ✨ v1.1.0 新增 / 改动

- 📚 **Obsidian 知识库**（`/data/kb/`）：保留嵌套目录与相对路径（≤5 层、300 篇、单篇 ≤48KB、总量 ≤1.6MB），只收 `.md/.markdown/.txt`，跳过 `.obsidian`/`.trash` 等隐藏目录与附件；停用清单 `/data/kb_disabled.txt`。
- 🌐 **Wi-Fi 网页导入**：知识库列表按 `I` 进入导入页，同一 Wi-Fi 下浏览器打开 `http://<设备IP>:8080`，选整个库文件夹（`webkitdirectory`）或多选笔记逐个上传，页面显示进度；设备端流式写 `.kbtmp` 后原子改名，自动刷新篇数。仅导入页停留期间开启 8080 服务。
- 🔌 **USB 串口导入**：`python tools/kb_import.py COM6 <库目录>`（另支持 `--list` / `--query "问题"` / `--dry-run`），走 `kbput <bytes> <relpath>` → `#KBRDY` → 原始字节 → `#KBOK` 协议。
- 📖 **设备端管理**：列表 / 阅读（自动滚动 + 百分比）/ 编辑（拼音输入、末尾追加、退格、`Enter` 换行、`` ` `` 保存）/ 导入四屏；列表 `T` 启停、`D` 连按两次删除、`N` 新建笔记。
- 🧠 **Markdown → 纯文本渲染**：去 frontmatter（`title:` 做标题优先）、`#` 标题、`- [ ]`→`□`、`- [x]`→`■`、`[[a|b]]`→`b`、`[[a#b]]`→`a b`、`![[图]]`→`[图:x]`、`[t](url)`→`t (url)`、去强调/代码标记、表格竖线转空格。
- 🤖 **AI 检索增强（RAG）**：英文词 + 中文连续 bigram 分词（去停用词），扫描全部启用笔记切块打分（词频 × 长度权重 + 标题/路径加权），取 ≤4 块、≤3000 字节拼进 system prompt，附「目录 + 必须严格依据片段 + 无命中就说“知识库中没有找到相关内容” + 标注（来源：标题）」；AI 页顶栏 `KB N篇 / KB 空 / KB 关`，`Ctrl+K` 任意页开关知识库上下文，对话流显示 `· 知识库：引用 N 篇（…）`。
- 🏠 **主页三卡片 Hub**：启动直接进主页（○ 任务 / ■ 知识 / ● AI），左右键或 `,` `/` 选卡、`Enter` 进入，`T/K/A/N/S/H` 快捷字母；设置扩为 7 行（第 7 行「知识库 开 · N 篇 ›」，可切换开关并查看启用篇数）；关于页键位说明同步更新；旧主菜单移除。
- ⌨️ **无 Fn 直接键位**（Cardputer ADV 重写 TCA8418 驱动）：`` ` `` = Esc，非输入态 `;` `.` = 上/下、`,` `/` = 左/右、`Backspace` 返回，列表 `N/E/D/T/H/M/Space/Tab` 直接操作；独立修饰键码避免与 `K_ENTER` 冲突。
- 🩹 **显示抗闪烁**：背光改 100% 常亮（256Hz 10-bit LEDC 在 80% 占空比下闪烁），LVGL 单块整屏缓冲 + PARTIAL 模式整屏一次提交，光标闪烁只改单个 label 文本不再整树重建；`sdkconfig.defaults` 的 `CONFIG_LWIP_MAX_SOCKETS` 提到 8（`esp_http_server` 需要）。
- 🧪 **真机验证**：4 篇样例（含中文嵌套路径 / frontmatter / 任务列表 / wiki 链接）经串口与 Wi-Fi 网页两种通道导入；`kbquery` 中文/英文命中与未命中行为正确；设备端编辑保存、新建、启停、两次确认删除均通过；mock OpenAI SSE 端点确认 system prompt 含检索片段与规则、回答流式上屏并显示引用来源；主机单元测试 `ALL KB TESTS PASSED`。

## 🛠️ 修掉的真机坑（都踩过，记一下）

- 🕳️ httpd 默认 `max_open_sockets=7` 超过 `LWIP_MAX_SOCKETS-3` 上限，`httpd_start` 直接返回 `ESP_ERR_INVALID_ARG` → 显式设 4 个并加 1.5s 重试节流。
- 💥 httpd 任务栈 8KB 在 `read_file()`/`scan_dir()` 栈上 8KB/1.2KB 缓冲叠加后溢出，表现为上传成功后 `malloc/free target pointer is outside heap areas` 崩溃重启 → 缓冲改堆分配、httpd 栈提到 10KB。

---

# 🌳📟 Bonsai GTD for Cardputer ADV — v1.0.0 首发！（2026-12-21）

> 🪴 **Palm OS 的盆景树，终于在一个没有 PSRAM 的 ESP32-S3 上开枝散叶了！**
>
> 240×135 的小屏、512KB SRAM、8MB Flash —— 我们硬是把 5 屏新 UI、精简拼音输入法、~3,900 字形四档字库、5 套主题 × 明暗、AI 流式对话和 JSON 掉电保存全都塞了进去，开机还给你留了约 **210KB** 空闲堆当零花钱 💰🌱

## 🎁 这次塞进你兜里的宝贝

| 文件 | 说明 | 烧录地址 |
|---|---|---|
| ⭐ `bonsai-gtd-adv-v1.0.0-full.bin` | **合并镜像**（bootloader + 分区表 + app），懒人直刷，2,510,928 B | `0x0` |
| `bonsai-gtd-adv-v1.0.0-app.bin` | 只更新 app（2,445,392 B，factory 5MB 分区占 47%） | `0x10000` |
| `bootloader.bin` | ESP32-S3 引导（20,784 B） | `0x0` |
| `partition-table.bin` | 分区表（3,072 B） | `0x8000` |
| `flash_args.txt` | 拆分烧录参数（dio / 80MHz / 8MB） | — |
| `SHA256SUMS` | 全部资产校验和，刷前对一眼 🧾 | — |
| `bonsai-gtd-adv-1.0.0-src.tar.gz` | tag `v1.0.0` 源码快照（不含 LVGL，`idf.py` 会自动拉取） | — |

### 🔥 一键烧录

```bash
esptool --chip esp32s3 -p <PORT> -b 460800 write_flash 0x0 bonsai-gtd-adv-v1.0.0-full.bin
```

> 建议先 `erase_flash` 再刷，首次启动会重新种下 9 条演示数据；原生 USB-Serial-JTAG 上若 App 卡住进不去下载模式，按住 **BtnG0 + BtnRST** 松手即可。

## ✨ v1.0.0 有啥好玩的

- 🌳 **大纲式 GTD**：待办 / 任务 / 项目 / 备注；优先级 无/高/中/低；状态 待办/进行中/等待/已完成；到期日、进度、分类标签、备注；6 视图（全部 / 未完成 / 下一步 / 等待中 / 项目 / 本周到期）`Tab` 循环；折叠展开 + 派生进度。
- 🖥️ **5 屏新 UI（240×135 原生重排）**：大纲 5×18px 列表 · 详情 5 chips + 进度条 · 编辑 + 底部 35px 候选栏 · AI 流式对话 · 设置 6 行；另有菜单 / 关于 / AI 配置 / 文本输入。
- 🉑 **精简拼音输入法**：4,082 个 GB2312 一级单字 + 6,571 个高频词（135KB `pinyin.bin`），每 key ≤6 候选；`Ctrl+Space` 中/英，空格上屏首候选，`1–5` 选词，`,` `.` 翻页；实测 `zhengli` → `1 整理`。
- 🔤 **中文字库**：Noto Sans CJK SC 子集（~3,900 字形），10 / 11 / 12 / 14 px 四档 4bpp，设置页即时全局切换。
- 🎨 **5 主题 × 明暗**：北欧 / 国风 / 现代 / 科技 / Citypop，浅色 / 深色 / 自动（06:00–17:59 浅，其余深）。
- 💾 **单文件 JSON 存储**：`/data/bonsai.json`（FATFS + wear_leveling 2.875MB），条目 + 视图 + 设置 + 对话记录，原子写（临时文件 + rename），首次启动自动种子。
- 🤖 **AI 流式对话**：OpenAI 兼容 `/chat/completions` SSE，HTTPS（内置 CA bundle）或局域网 HTTP，后台任务 + `Esc` 取消不卡 UI；上下文 = 最近 6 条 + GTD 大纲摘要（≤1800 字节）。
- 💬 **人话提示**：未配 Wi-Fi 时直接告诉你「请先到 设置 → Wi-Fi 填写名称和密码」而不是甩一个 `ESP_ERR_HTTP_CONNECT`；已配未连上提示「Wi-Fi 未连接：请检查密码/信号，稍候重试」，草稿保留。
- ⚙️ **设置页**：主题 / 明暗 / 字号 / 输入法 / Wi-Fi（密码掩码）/ AI 配置（地址、模型、Key 掩码 `••••••（已设置）`）。
- 🧪 **真机自检**：烧录到 COM8 实测 `selftest: dict=ok lookup(zhengli)=ok first=整理`、`items=9 views=6 chat=0 heap_free≈210620 heap_min≈210588`。

## 🧾 校验和（核心资产）

```text
ff3a7f731779f6db823efcca8a84578bb3e9c6588c8aff0dceb91b34b6160e9e  bonsai-gtd-adv-v1.0.0-full.bin
6767283d82e865f8590f46962f0d45009839d31c80c104bace4d374cacdb7afc  bonsai-gtd-adv-v1.0.0-app.bin
```

完整列表见 Release 附件 `SHA256SUMS`。

## ⚠️ 已知限制 / 没做

- 🖥️ 面板 `MADCTL 0x6C` / `RAMCTRL 0xC8` 的最终观感需以真机肉眼为准；偏色可改 `main/display.c` 的 `RAMCTRL` 为 M5GFX 原值 `0xC0`。
- 🤖 AI 真实 LLM 回复需自备 2.4GHz Wi-Fi 与 API Key（默认地址 `https://api.minimaxi.com/v1`、模型 `MiniMax-Text-01`，可在设置里改）。
- 🉑 拼音词库按 GB2312 一级字 + 高频词裁剪；五笔未实现；Wi-Fi 密码 / API Key 明文存本机 Flash。
- 📷 `docs/img/` 是 240×135 布局重绘的界面示意图，不是真机屏摄。
- 🗓️ 路线图：M5Burner / M5Launcher 素材、真机照片、OTA、更多词库。

## 📄 许可

MIT。第三方：LVGL 9.4.0（MIT）、Rime `pinyin_simp`（Apache-2.0）、Noto Sans CJK SC 子集（OFL-1.1），详见仓库 `THIRD_PARTY_NOTICES.md`。
