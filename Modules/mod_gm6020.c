#include "mod_gm6020.h"

static bsp_can_port_e s_port;
static uint8_t        s_bound;

/*
 * Latest feedback per motor. The RX interrupt writes and the main loop reads,
 * so each snapshot uses a sequence counter: even = stable, odd = ISR writing.
 */
static volatile gm6020_fb_t s_fb[MOD_GM6020_NUM];
static volatile uint32_t    s_frames[MOD_GM6020_NUM];
static volatile uint32_t    s_seq[MOD_GM6020_NUM];
static volatile uint32_t    s_rx_errors;

static void on_can_rx(bsp_can_port_e port, const bsp_can_frame_t *frame)
{
    gm6020_fb_t fb;
    uint8_t     id;
    bsp_err_e   ret;

    if (frame == 0 || port != s_port) { return; }

    id = gm6020_id_from_fb_id(frame->id);
    if (id == 0u) { return; }

    if (frame->ide != 0u || frame->rtr != 0u || frame->dlc != 8u) {
        s_rx_errors++;
        return;
    }

    ret = gm6020_unpack_feedback(frame->data, &fb);
    if (ret != BSP_OK) {
        s_rx_errors++;
        return;
    }

    s_seq[id - 1u]++;
    s_fb[id - 1u] = fb;
    s_frames[id - 1u]++;
    s_seq[id - 1u]++;
}

bsp_err_e mod_gm6020_init(bsp_can_port_e port)
{
    bsp_err_e ret;

    if ((unsigned)port >= (unsigned)BSP_CAN_MAX) { return BSP_ERR_PARAM; }

    s_bound = 0u;
    s_port  = port;

    ret = bsp_can_register_rx_cb(port, on_can_rx);
    if (ret != BSP_OK) { return ret; }

    s_bound = 1u;
    return BSP_OK;
}

bsp_err_e mod_gm6020_send_voltages(const int32_t volts[MOD_GM6020_NUM],
                                   uint32_t timeout_ms)
{
    bsp_can_frame_t frame;
    bsp_err_e       ret;
    uint8_t         i;

    if (volts == 0)   { return BSP_ERR_PARAM; }
    if (s_bound == 0u) { return BSP_ERR_STATE; }

    frame.ide = 0u;
    frame.rtr = 0u;
    frame.dlc = 8u;

    /* Motors 1..4 -> 0x1FF, two big-endian bytes each. */
    frame.id = GM6020_CTRL_ID_1_4;
    for (i = 0u; i < 4u; i++) {
        gm6020_pack_voltage(volts[i], &frame.data[i * 2u]);
    }
    ret = bsp_can_send(s_port, &frame, timeout_ms);
    if (ret != BSP_OK) { return ret; }

    /* Motors 5..7 -> 0x2FF; the last two bytes are unused and sent as 0. */
    frame.id = GM6020_CTRL_ID_5_7;
    for (i = 0u; i < 3u; i++) {
        gm6020_pack_voltage(volts[4u + i], &frame.data[i * 2u]);
    }
    frame.data[6] = 0u;
    frame.data[7] = 0u;
    return bsp_can_send(s_port, &frame, timeout_ms);
}

bsp_err_e mod_gm6020_get_feedback(uint8_t id, gm6020_fb_t *out)
{
    uint32_t s1;
    uint32_t s2;

    if (out == 0 || id < 1u || id > MOD_GM6020_NUM) { return BSP_ERR_PARAM; }
    if (s_frames[id - 1u] == 0u)                     { return BSP_ERR_STATE; }

    for (;;) {
        s1 = s_seq[id - 1u];
        if ((s1 & 1u) != 0u) { continue; }   /* writer updating; retry */
        *out = s_fb[id - 1u];
        s2 = s_seq[id - 1u];
        if (s1 == s2) { break; }
    }

    return BSP_OK;
}

int mod_gm6020_online(uint8_t id)
{
    if (id < 1u || id > MOD_GM6020_NUM) { return 0; }
    return (s_frames[id - 1u] != 0u) ? 1 : 0;
}

uint32_t mod_gm6020_frames(uint8_t id)
{
    if (id < 1u || id > MOD_GM6020_NUM) { return 0u; }
    return s_frames[id - 1u];
}

uint32_t mod_gm6020_rx_errors(void)
{
    return s_rx_errors;
}
