#pragma once
#ifdef HAS_BLE_WRITER

#ifdef OEPL_USE_NIMBLE
class NimBLEClient;
#else
class BLEClient;
#endif

void BLETask(void* parameter);
bool BLE_taskHung();
// drops the link to peer (BLE byte order) when the calls in between take longer than timeoutMs
#ifdef OEPL_USE_NIMBLE
void BLE_guardStart(const uint8_t peer[6], uint32_t timeoutMs, NimBLEClient* client);
#else
void BLE_guardStart(const uint8_t peer[6], uint32_t timeoutMs);
#endif
void BLE_guardStop();

#endif
