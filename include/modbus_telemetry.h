#ifndef MOTORGUARD_MODBUS_TELEMETRY_H
#define MOTORGUARD_MODBUS_TELEMETRY_H

#include <stdint.h>
#include "machine_monitor.h"
#include "nanomodbus.h"

/* Holding register map (addresses 0..7) */
#define MB_REG_RPM              0
#define MB_REG_CURRENT_CA       1   /* Current RMS * 100 (centi-Amps) */
#define MB_REG_TEMP_DC          2   /* Temperature * 10  (deci-deg C) */
#define MB_REG_VIB_UMS          3   /* Vibration RMS * 1000 (um/s)    */
#define MB_REG_SIDEBAND_DB_OFF  4   /* (int)(sideband_db * 10) + 1000 */
#define MB_REG_HEALTH_SCORE     5   /* 0 .. 100                       */
#define MB_REG_MACHINE_STATE    6   /* 0..3                           */
#define MB_REG_ALERT_MASK       7   /* Alert bitmask                  */
#define MB_REG_COUNT            8

typedef struct {
    uint16_t regs[MB_REG_COUNT];
    uint8_t unit_id;
} modbus_reg_bank_t;

void modbus_bank_init(modbus_reg_bank_t *bank, uint8_t unit_id);
void modbus_bank_sync_from_monitor(modbus_reg_bank_t *bank, const machine_monitor_t *mon);

/* In-memory RTU loopback self-test verifying real nanoMODBUS client <-> server framing + CRC16 */
int modbus_telemetry_loopback_read(
    const modbus_reg_bank_t *bank,
    uint16_t out_regs[MB_REG_COUNT]
);

#endif /* MOTORGUARD_MODBUS_TELEMETRY_H */
