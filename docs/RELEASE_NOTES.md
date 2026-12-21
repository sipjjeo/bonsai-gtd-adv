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
