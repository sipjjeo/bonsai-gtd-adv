# Publish Record · Bonsai GTD for Cardputer ADV

Keep this file in the project root and update it when the repository, release assets details, or verification status change.

## Repository

- GitHub: <https://github.com/sipjjeo/bonsai-gtd-adv> (public, default branch `main`)
- Owner / uploader: `sipjjeo` (`154585853+sipjjeo@users.noreply.github.com`, commit email hidden)
- License: MIT (see `LICENSE`)
- Description: 🌳📟 Bonsai GTD for M5Stack Cardputer ADV — 240×135 ESP-IDF firmware: outline GTD, trimmed Pinyin IME, 5 themes × light/dark, streaming AI chat. 把盆景大纲树种进 512KB SRAM 的口袋里 🌱
- Topics: `esp32-s3` `esp-idf` `cardputer` `cardputer-adv` `m5stack` `gtd` `lvgl` `pinyin` `firmware` `bonsai`
- Homepage / design report: <https://4mpeb5pantx4h.doubao.link/app/app_17mbhkehdy4>

## Release

- Tag: `v1.0.0`
- Release: <https://github.com/sipjjeo/bonsai-gtd-adv/releases/tag/v1.0.0> (Latest, release id `490673920`, tags `v1.0.0`, target `main`, created 2026-12-21)
- Assets (7, all `uploaded`): `bonsai-gtd-adv-v1.0.0-full.bin`, `bonsai-gtd-adv-v1.0.0-app.bin`, `bootloader.bin`, `partition-table.bin`, `flash_args.txt`, `SHA256SUMS`, `bonsai-gtd-adv-1.0.0-src.tar.gz`

## Firmware identity (built & flashed to Cardputer ADV on COM8, 2026-12-20)

- `bonsai-gtd-adv-v1.0.0-full.bin` (2,510,928 B) sha256 `ff3a7f731779f6db823efcca8a84578bb3e9c6588c8aff0dceb91b34b6160e9e`
- `bonsai-gtd-adv-v1.0.0-app.bin` (2,445,392 B) sha256 `6767283d82e865f8590f46962f0d45009839d31c80c104bace4d374cacdb7afc`
- `bootloader.bin` (20,784 B) sha256 `9555bf448d235c70d5e066a32d959ba1420dc69c05a3f7c66c3bfe43b6ea6dbb`
- `partition-table.bin` (3,072 B) sha256 `211881ac4531994fcd1f8c1a6fc5df8eff644c4f371720365ef74ae56dd188ec`
- On-device self-test after flashing: `selftest: dict=ok lookup(zhengli)=ok first=整理`, `items=9 views=6 chat=0`, `heap_free≈210620`, `heap_min≈210588`

## Verification checklist

- [x] Repo created public; `main` + tag `v1.0.0` pushed
- [x] No secrets / local paths / build outputs committed (`.gitignore` excludes `build/`, `sdkconfig`, `managed_components/`, `firmware/`)
- [x] LICENSE (MIT), README (emoji), THIRD_PARTY_NOTICES, docs/img UI redraws, docs/RELEASE_NOTES.md included
- [x] Release v1.0.0 published as Latest with all 7 assets (2026-12-21)
- [x] Re-downloaded all 7 assets from GitHub and `sha256sum -c SHA256SUMS` passed for all 6 listed files (SHA256SUMS and flash_args.txt verified by content)

## Release v1.1.0 — 知识库版 + 初代 Cardputer v1.1 移植（2026-12-21）

- Tag / Release: `v1.1.0`（target `main`）
- Assets:
  - `bonsai-gtd-cardputer-v11-full.bin` (3,742,144 B) sha256 `c97295a834efe7c28a4374a50464f93d034f0f1ddb8ad74b9ce24b117ed08b79` — 初代 Cardputer v1.0/v1.1 合并镜像，刷 `0x0`
  - `bonsai-gtd-cardputer-v11-app.bin` (3,676,608 B) sha256 `ca1a5c8dbc227063e6d76abc8018753894e55b9c48a21b3a1fbb0d774b9d6f63` — 初代 Cardputer 仅 app，刷 `0x10000`
  - `bonsai-gtd-adv-v1.1.0-full.bin` (3,759,104 B) sha256 `69ce82bb219ebfbe72141ad102ba3cdb83e4f1cfb465acff2294660f860b7ac9` — Cardputer ADV 合并镜像（esptool `merge-bin`：v1.0.0 bootloader @0x0 + partition-table @0x8000 + v1.1.0 app @0x10000，dio/80m/8MB），刷 `0x0`，M5Burner 上传用
  - `bonsai-gtd-adv-v1.1.0-app.bin` (3,693,568 B) sha256 `53aff6aae59ec3b8e02d34be10d4d4a0a50d6940471190ce8b56902643f7176c` — Cardputer ADV 仅 app，刷 `0x10000`
  - `SHA256SUMS` — 上述四个固件的校验和
- 源码: commits `25b68ec..6f5e9a7`（Obsidian 知识库 / 知识图谱 / 字体修复 / Cardputer v1.1 IO 矩阵键盘）
- 初代 Cardputer v1.1 真机验证：COM3 写入合并镜像 `Hash of data verified`，启动日志 `Bonsai GTD (Cardputer v1.1) starting`、`kbd: Cardputer v1.1 IO-matrix keyboard ready (OUT=8/9/11 IN=13/15/3/4/5/6/7)`、`selftest: heap_free=161120`
