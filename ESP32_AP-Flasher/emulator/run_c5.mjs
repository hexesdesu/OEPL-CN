// Headless ESP32-C5 firmware run on Espressif's esp-emulator (WASM build via Node.js).
//
// Usage:
//   node run_c5.mjs [merged.bin] [cycles]
//
// Defaults: merged.bin = ./BLE_ONLY_C5_R8_merged.bin, cycles = 120000000.
// Requires the downloaded WASM pkg (esp-emu-1.2.0-wasm/www/pkg) and the C5
// rev100 ROM ELF (esp32c5_rev100_rom.elf) in this folder - see README.md.

import { readFileSync, existsSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const PKG = resolve(HERE, 'esp-emu-1.2.0-wasm/www/pkg');
const FW = resolve(HERE, process.argv[2] || 'BLE_ONLY_C5_R8_merged.bin');
const ROM = resolve(HERE, 'esp32c5_rev100_rom.elf');
const MAX_CYCLES = Number(process.argv[3] || 120000000);

for (const [label, p] of [['WASM pkg', `${PKG}/esp_emu.js`], ['firmware', FW], ['ROM ELF', ROM]]) {
  if (!existsSync(p)) {
    console.error(`Missing ${label}: ${p}\nRun the download steps in README.md first.`);
    process.exit(1);
  }
}

const mod = await import(pathToFileURL(`${PKG}/esp_emu.js`).href);
await mod.default(readFileSync(`${PKG}/esp_emu_bg.wasm`));
const { WasmEmulator } = mod;

console.log('--- esp-emulator: esp32c5 ---');
const emu = new WasmEmulator('esp32c5');
emu.load_rom_elf(new Uint8Array(readFileSync(ROM)));
emu.set_boot_from_rom(true);
emu.set_wifi_config('myssid', 'mypassword');
emu.load_firmware(new Uint8Array(readFileSync(FW)));

let restarts = 0;
const BATCH = 200000;
const maxBatches = Math.ceil(MAX_CYCLES / BATCH);

for (let i = 0; i < maxBatches; i++) {
  const out = emu.run_batch(BATCH);
  if (out) process.stdout.write(out);
  if (emu.needs_restart()) {
    restarts++;
    console.log(`\n--- restart #${restarts} ---`);
    emu.restart();
  }
  if (emu.faulted()) {
    console.log('\n--- FAULT ---');
    console.log(emu.fault_report());
    break;
  }
}
console.log(`\n--- done: ${emu.cycles()} cycles, ${restarts} restarts ---`);
