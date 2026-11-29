#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
UPSTREAM="${1:-${ROOT}/../oepl_fork}"

if [ ! -d "$UPSTREAM" ]; then
  echo "找不到上游工作区: $UPSTREAM"
  echo "用法: bash scripts/sync_upstream.sh <上游目录>"
  exit 1
fi

FILES=(
  genfilelist.py
  oepl-definitions.h
  oepl-esp-ap-proto.h
  oepl-proto.h
  oepl-radio-v2.h
  tag_types.h
  ESP32_AP-Flasher/CMakeLists.txt
  ESP32_AP-Flasher/gzip_wwwfiles.py
  resources/README.md
)

DIRS=(
  ESP32_AP-Flasher/src
  ESP32_AP-Flasher/include
  ESP32_AP-Flasher/lib
  ESP32_AP-Flasher/lib2
  ESP32_AP-Flasher/wwwroot
  ESP32_AP-Flasher/data
  Tag_Flasher
  binaries/ZBS-AP
)

for f in "${FILES[@]}"; do
  if [ -f "$UPSTREAM/$f" ]; then
    mkdir -p "$ROOT/$(dirname "$f")"
    cp "$UPSTREAM/$f" "$ROOT/$f"
    echo "同步文件: $f"
  fi
done

for d in "${DIRS[@]}"; do
  if [ -d "$UPSTREAM/$d" ]; then
    mkdir -p "$ROOT/$d"
    cp -R "$UPSTREAM/$d/." "$ROOT/$d/"
    echo "同步目录: $d"
  fi
done

TAGTYPE_KEEP=(
  00 01 02 03 04 05 11 12 22 26
  28 29 2A 2B 2C 2D 2E 2F
  30 31 32 33 34 35 36 37 38 3C
  40 41 42 43 44 45 46 47 48 49 4A 4B 4C 4D 4E 4F
  53 90 91 92 93
  54 55 56 57 58 59 5A 60 61 62 63 66 67 68 69 6A 6B 6C 6D 6E 6F 70 71
  F0 FA
)

mkdir -p "$ROOT/resources/tagtypes"
for id in "${TAGTYPE_KEEP[@]}"; do
  src="$UPSTREAM/resources/tagtypes/$id.json"
  if [ -f "$src" ]; then
    cp "$src" "$ROOT/resources/tagtypes/$id.json"
  fi
done
echo "同步 tagtype: ${#TAGTYPE_KEEP[@]} 个白名单文件（未删除本地其他文件）"

echo
echo "同步完成。"
echo "以下文件未被覆盖，请手动检查差异："
echo "  ESP32_AP-Flasher/platformio.ini"
echo "  ESP32_AP-Flasher/s2_no_ota.csv"
echo "  README.md / UPSTREAM.md / docs/ / firmware/ / patches/ / scripts/"
echo
echo "下一步请运行: bash scripts/build_s2_cn.sh"
