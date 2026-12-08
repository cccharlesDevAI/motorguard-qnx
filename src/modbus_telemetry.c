#include "modbus_telemetry.h"
#include <string.h>

typedef struct {
    uint8_t req_buf[260];
    uint16_t req_len;
    uint16_t req_pos;

    uint8_t resp_buf[260];
    uint16_t resp_len;
    uint16_t resp_pos;

    const modbus_reg_bank_t *bank;
    nmbs_t server;
} mb_loopback_ctx_t;

void modbus_bank_init(modbus_reg_bank_t *bank, uint8_t unit_id) {
    memset(bank, 0, sizeof(*bank));
    bank->unit_id = unit_id ? unit_id : 1u;
}

static uint16_t clamp_u16(float v) {
    if (v <= 0.0f) return 0u;
    if (v >= 65535.0f) return 65535u;
    return (uint16_t)(v + 0.5f);
}

void modbus_bank_sync_from_monitor(modbus_reg_bank_t *bank, const machine_monitor_t *mon) {
    const mcsa_result_t *r = &mon->last_reading;
    bank->regs[MB_REG_RPM]             = clamp_u16(r->rpm);
    bank->regs[MB_REG_CURRENT_CA]      = clamp_u16(r->i_rms_avg * 100.0f);
    bank->regs[MB_REG_TEMP_DC]         = clamp_u16(r->temp_c * 10.0f);
    bank->regs[MB_REG_VIB_UMS]         = clamp_u16(r->vib_rms_mms * 1000.0f);
    bank->regs[MB_REG_SIDEBAND_DB_OFF] = clamp_u16((r->sideband_ratio_db * 10.0f) + 1000.0f);
    bank->regs[MB_REG_HEALTH_SCORE]    = (uint16_t)mon->health_score;
    bank->regs[MB_REG_MACHINE_STATE]   = (uint16_t)mon->state;
    bank->regs[MB_REG_ALERT_MASK]      = (uint16_t)(mon->active_alerts & 0xFFFFu);
}

static int32_t srv_read(uint8_t *buf, uint16_t count, int32_t byte_timeout_ms, void *arg) {
    (void)byte_timeout_ms;
    mb_loopback_ctx_t *ctx = (mb_loopback_ctx_t *)arg;
    uint16_t avail = (uint16_t)(ctx->req_len - ctx->req_pos);
    uint16_t n = (count < avail) ? count : avail;
    if (n > 0) {
        memcpy(buf, ctx->req_buf + ctx->req_pos, n);
        ctx->req_pos = (uint16_t)(ctx->req_pos + n);
    }
    return (int32_t)n;
}

static int32_t srv_write(const uint8_t *buf, uint16_t count, int32_t byte_timeout_ms, void *arg) {
    (void)byte_timeout_ms;
    mb_loopback_ctx_t *ctx = (mb_loopback_ctx_t *)arg;
    if ((uint32_t)ctx->resp_len + count > sizeof(ctx->resp_buf)) {
        return -1;
    }
    memcpy(ctx->resp_buf + ctx->resp_len, buf, count);
    ctx->resp_len = (uint16_t)(ctx->resp_len + count);
    return (int32_t)count;
}

static nmbs_error handle_read_holding_registers(
    uint16_t address,
    uint16_t quantity,
    uint16_t *registers_out,
    uint8_t unit_id,
    void *arg
) {
    (void)unit_id;
    mb_loopback_ctx_t *ctx = (mb_loopback_ctx_t *)arg;
    if ((uint32_t)address + quantity > MB_REG_COUNT) {
        return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    }
    for (uint16_t i = 0; i < quantity; i++) {
        registers_out[i] = ctx->bank->regs[address + i];
    }
    return NMBS_ERROR_NONE;
}

static int32_t cli_write(const uint8_t *buf, uint16_t count, int32_t byte_timeout_ms, void *arg) {
    (void)byte_timeout_ms;
    mb_loopback_ctx_t *ctx = (mb_loopback_ctx_t *)arg;
    if ((uint32_t)ctx->req_len + count > sizeof(ctx->req_buf)) {
        return -1;
    }
    memcpy(ctx->req_buf + ctx->req_len, buf, count);
    ctx->req_len = (uint16_t)(ctx->req_len + count);
    /* Complete RTU request written -> synchronously poll nanoMODBUS server */
    nmbs_server_poll(&ctx->server);
    return (int32_t)count;
}

static int32_t cli_read(uint8_t *buf, uint16_t count, int32_t byte_timeout_ms, void *arg) {
    (void)byte_timeout_ms;
    mb_loopback_ctx_t *ctx = (mb_loopback_ctx_t *)arg;
    uint16_t avail = (uint16_t)(ctx->resp_len - ctx->resp_pos);
    uint16_t n = (count < avail) ? count : avail;
    if (n > 0) {
        memcpy(buf, ctx->resp_buf + ctx->resp_pos, n);
        ctx->resp_pos = (uint16_t)(ctx->resp_pos + n);
    }
    return (int32_t)n;
}

int modbus_telemetry_loopback_read(
    const modbus_reg_bank_t *bank,
    uint16_t out_regs[MB_REG_COUNT]
) {
    mb_loopback_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.bank = bank;

    nmbs_platform_conf srv_conf;
    nmbs_platform_conf_create(&srv_conf);
    srv_conf.transport = NMBS_TRANSPORT_RTU;
    srv_conf.read = srv_read;
    srv_conf.write = srv_write;
    srv_conf.arg = &ctx;

    nmbs_callbacks callbacks;
    nmbs_callbacks_create(&callbacks);
    callbacks.read_holding_registers = handle_read_holding_registers;
    callbacks.arg = &ctx;

    if (nmbs_server_create(&ctx.server, bank->unit_id, &srv_conf, &callbacks) != NMBS_ERROR_NONE) {
        return -1;
    }

    nmbs_platform_conf cli_conf;
    nmbs_platform_conf_create(&cli_conf);
    cli_conf.transport = NMBS_TRANSPORT_RTU;
    cli_conf.read = cli_read;
    cli_conf.write = cli_write;
    cli_conf.arg = &ctx;

    nmbs_t client;
    if (nmbs_client_create(&client, &cli_conf) != NMBS_ERROR_NONE) {
        return -2;
    }
    nmbs_set_destination_rtu_address(&client, bank->unit_id);

    nmbs_error err = nmbs_read_holding_registers(&client, 0, MB_REG_COUNT, out_regs);
    return (err == NMBS_ERROR_NONE) ? 0 : -(int)err;
}
