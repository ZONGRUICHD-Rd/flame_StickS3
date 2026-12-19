#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

ENV_NAME="m5stack-cardputer-adv"
BUILD_DIR=".pio/build/${ENV_NAME}"
OUT_BIN="${1:-flame-cardputer-adv-factory.bin}"

BOOTLOADER="${BUILD_DIR}/bootloader.bin"
PARTITIONS="${BUILD_DIR}/partitions.bin"
FIRMWARE="${BUILD_DIR}/firmware.bin"

BOOT_APP0=""
if [[ -f "${HOME}/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" ]]; then
  BOOT_APP0="${HOME}/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
else
  BOOT_APP0="$(find "${HOME}/.platformio/packages" -name boot_app0.bin | head -n 1 || true)"
fi

missing=0
for f in "$BOOTLOADER" "$PARTITIONS" "$FIRMWARE" "$BOOT_APP0"; do
  if [[ -z "$f" || ! -f "$f" ]]; then
    echo "[ERROR] Missing file: ${f:-boot_app0.bin}"
    missing=1
  fi
done
if [[ "$missing" -ne 0 ]]; then
  echo "Build the project with PlatformIO first: pio run"
  exit 1
fi

ESPTOOL=(esptool)
if ! command -v esptool >/dev/null 2>&1; then
  ESPTOOL=(python3 -m esptool)
fi

echo "[INFO] Output : ${OUT_BIN}"
echo "[INFO] Layout : 0x0000 bootloader / 0x8000 partitions / 0xE000 boot_app0 / 0x10000 firmware"

"${ESPTOOL[@]}" --chip esp32s3 merge-bin \
  -o "${OUT_BIN}" \
  --flash-mode dio \
  --flash-freq 80m \
  --flash-size 8MB \
  0x0000 "${BOOTLOADER}" \
  0x8000 "${PARTITIONS}" \
  0xe000 "${BOOT_APP0}" \
  0x10000 "${FIRMWARE}"

echo "[SUCCESS] Created ${OUT_BIN} ($(wc -c < "${OUT_BIN}") bytes)"
echo "Flash offset: 0x0000"
