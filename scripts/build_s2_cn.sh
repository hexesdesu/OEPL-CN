#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROJECT="$ROOT/ESP32_AP-Flasher"

if [ -x "/c/Users/sxhex/.platformio/penv/Scripts/platformio.exe" ]; then
  PIO="/c/Users/sxhex/.platformio/penv/Scripts/platformio.exe"
else
  PIO="platformio"
fi

echo "使用 PlatformIO: $PIO"
echo "项目目录: $PROJECT"

python "$PROJECT/gzip_wwwfiles.py"
"$PIO" run -e S2_CN --project-dir "$PROJECT"
"$PIO" run -e S2_CN -t buildfs --project-dir "$PROJECT"

echo
echo "编译完成。"
echo "输出目录: $PROJECT/.pio/build/S2_CN/"
echo "发布固件目录: $ROOT/firmware/"
echo "脚本不会自动覆盖 firmware/ 中的现有固件。"
