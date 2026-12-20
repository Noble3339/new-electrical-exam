#include "bsp_i2c.h"
#include "i2c.h"

static uint8_t           s_inited[BSP_I2C_MAX];
static uint8_t           s_busy[BSP_I2C_MAX];
static bsp_i2c_done_cb_t s_done_cb[BSP_I2C_MAX];

static I2C_HandleTypeDef *handle_of(bsp_i2c_port_e port)
{
    switch (port) {
    case BSP_I2C_1: return &hi2c2;   /* C board user I2C: PF0=SDA, PF1=SCL */
    default:        return 0;
    }
}

static int port_of(I2C_HandleTypeDef *h)
{
    if (h == &hi2c2) { return (int)BSP_I2C_1; }
    return -1;
}

static bsp_err_e map_hal(I2C_HandleTypeDef *h, HAL_StatusTypeDef st)
{
    if (st == HAL_OK)      { return BSP_OK; }
    if (st == HAL_BUSY)    { return BSP_ERR_BUSY; }
    if (st == HAL_TIMEOUT) { return BSP_ERR_TIMEOUT; }
    if (h != 0 && (h->ErrorCode & HAL_I2C_ERROR_AF) != 0u) {
        return BSP_ERR_NODEV;   /* address + write bit got no ACK */
    }
    return BSP_ERR_IO;
}

static uint16_t mem_size_of(uint8_t bytes)
{
    return (bytes == 1u) ? I2C_MEMADD_SIZE_8BIT : I2C_MEMADD_SIZE_16BIT;
}

bsp_err_e bsp_i2c_init(bsp_i2c_port_e port, const bsp_i2c_cfg_t *cfg)
{
    I2C_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_I2C_MAX || cfg == 0) { return BSP_ERR_PARAM; }
    if (cfg->speed_hz != 100000u && cfg->speed_hz != 400000u) { return BSP_ERR_PARAM; }
    if (s_busy[port] != 0u) { return BSP_ERR_BUSY; }

    h = handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    if (s_inited[port] != 0u) {
        if (HAL_I2C_DeInit(h) != HAL_OK) { return BSP_ERR_IO; }
        s_inited[port] = 0u;
    }

    /* HAL computes CCR / TRISE from PCLK1 (42 MHz on the C board). */
    h->Init.ClockSpeed       = cfg->speed_hz;
    h->Init.DutyCycle        = I2C_DUTYCYCLE_2;
    h->Init.OwnAddress1      = 0u;
    h->Init.AddressingMode   = I2C_ADDRESSINGMODE_7BIT;
    h->Init.DualAddressMode  = I2C_DUALADDRESS_DISABLE;
    h->Init.OwnAddress2      = 0u;
    h->Init.GeneralCallMode  = I2C_GENERALCALL_DISABLE;
    h->Init.NoStretchMode    = I2C_NOSTRETCH_DISABLE;

    if (HAL_I2C_Init(h) != HAL_OK) { return BSP_ERR_IO; }

    s_inited[port] = 1u;
    s_busy[port]   = 0u;
    s_done_cb[port] = 0;
    return BSP_OK;
}

bsp_err_e bsp_i2c_deinit(bsp_i2c_port_e port)
{
    I2C_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_I2C_MAX) { return BSP_ERR_PARAM; }
    if (s_inited[port] == 0u)                    { return BSP_ERR_STATE; }
    if (s_busy[port] != 0u)                      { return BSP_ERR_BUSY; }

    h = handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    if (HAL_I2C_DeInit(h) != HAL_OK) { return BSP_ERR_IO; }
    s_inited[port] = 0u;
    return BSP_OK;
}

static bsp_err_e check_idle(bsp_i2c_port_e port)
{
    if ((unsigned)port >= (unsigned)BSP_I2C_MAX) { return BSP_ERR_PARAM; }
    if (s_inited[port] == 0u) { return BSP_ERR_STATE; }
    if (s_busy[port] != 0u)   { return BSP_ERR_BUSY; }
    return BSP_OK;
}

bsp_err_e bsp_i2c_write(bsp_i2c_port_e port, uint8_t dev_addr,
                        const uint8_t *data, uint16_t len, uint32_t timeout_ms)
{
    I2C_HandleTypeDef *h;
    bsp_err_e          ret;

    ret = check_idle(port);
    if (ret != BSP_OK) { return ret; }
    if (data == 0 || len == 0u || dev_addr > 0x7Fu) { return BSP_ERR_PARAM; }

    h = handle_of(port);
    return map_hal(h, HAL_I2C_Master_Transmit(h, (uint16_t)dev_addr << 1,
                                              (uint8_t *)data, len, timeout_ms));
}

bsp_err_e bsp_i2c_read(bsp_i2c_port_e port, uint8_t dev_addr,
                       uint8_t *data, uint16_t len, uint32_t timeout_ms)
{
    I2C_HandleTypeDef *h;
    bsp_err_e          ret;

    ret = check_idle(port);
    if (ret != BSP_OK) { return ret; }
    if (data == 0 || len == 0u || dev_addr > 0x7Fu) { return BSP_ERR_PARAM; }

    h = handle_of(port);
    return map_hal(h, HAL_I2C_Master_Receive(h, (uint16_t)dev_addr << 1,
                                             data, len, timeout_ms));
}

bsp_err_e bsp_i2c_mem_write(bsp_i2c_port_e port, uint8_t dev_addr,
                            uint16_t mem_addr, uint8_t mem_addr_bytes,
                            const uint8_t *data, uint16_t len, uint32_t timeout_ms)
{
    I2C_HandleTypeDef *h;
    bsp_err_e          ret;

    ret = check_idle(port);
    if (ret != BSP_OK) { return ret; }
    if (data == 0 || len == 0u || dev_addr > 0x7Fu ||
        (mem_addr_bytes != 1u && mem_addr_bytes != 2u)) {
        return BSP_ERR_PARAM;
    }

    h = handle_of(port);
    return map_hal(h, HAL_I2C_Mem_Write(h, (uint16_t)dev_addr << 1, mem_addr,
                                        mem_size_of(mem_addr_bytes),
                                        (uint8_t *)data, len, timeout_ms));
}

bsp_err_e bsp_i2c_mem_read(bsp_i2c_port_e port, uint8_t dev_addr,
                           uint16_t mem_addr, uint8_t mem_addr_bytes,
                           uint8_t *data, uint16_t len, uint32_t timeout_ms)
{
    I2C_HandleTypeDef *h;
    bsp_err_e          ret;

    ret = check_idle(port);
    if (ret != BSP_OK) { return ret; }
    if (data == 0 || len == 0u || dev_addr > 0x7Fu ||
        (mem_addr_bytes != 1u && mem_addr_bytes != 2u)) {
        return BSP_ERR_PARAM;
    }

    h = handle_of(port);
    return map_hal(h, HAL_I2C_Mem_Read(h, (uint16_t)dev_addr << 1, mem_addr,
                                       mem_size_of(mem_addr_bytes),
                                       data, len, timeout_ms));
}

bsp_err_e bsp_i2c_mem_write_it(bsp_i2c_port_e port, uint8_t dev_addr,
                               uint16_t mem_addr, uint8_t mem_addr_bytes,
                               const uint8_t *data, uint16_t len,
                               bsp_i2c_done_cb_t cb)
{
    I2C_HandleTypeDef *h;
    HAL_StatusTypeDef  st;
    bsp_err_e          ret;

    ret = check_idle(port);
    if (ret != BSP_OK) { return ret; }
    if (data == 0 || len == 0u || dev_addr > 0x7Fu ||
        (mem_addr_bytes != 1u && mem_addr_bytes != 2u)) {
        return BSP_ERR_PARAM;
    }

    h = handle_of(port);
    s_busy[port]    = 1u;
    s_done_cb[port] = cb;

    st = HAL_I2C_Mem_Write_IT(h, (uint16_t)dev_addr << 1, mem_addr,
                              mem_size_of(mem_addr_bytes),
                              (uint8_t *)data, len);
    if (st != HAL_OK) {
        s_busy[port]    = 0u;
        s_done_cb[port] = 0;
        return map_hal(h, st);
    }
    return BSP_OK;
}

bsp_err_e bsp_i2c_mem_read_it(bsp_i2c_port_e port, uint8_t dev_addr,
                              uint16_t mem_addr, uint8_t mem_addr_bytes,
                              uint8_t *data, uint16_t len,
                              bsp_i2c_done_cb_t cb)
{
    I2C_HandleTypeDef *h;
    HAL_StatusTypeDef  st;
    bsp_err_e          ret;

    ret = check_idle(port);
    if (ret != BSP_OK) { return ret; }
    if (data == 0 || len == 0u || dev_addr > 0x7Fu ||
        (mem_addr_bytes != 1u && mem_addr_bytes != 2u)) {
        return BSP_ERR_PARAM;
    }

    h = handle_of(port);
    s_busy[port]    = 1u;
    s_done_cb[port] = cb;

    st = HAL_I2C_Mem_Read_IT(h, (uint16_t)dev_addr << 1, mem_addr,
                             mem_size_of(mem_addr_bytes),
                             data, len);
    if (st != HAL_OK) {
        s_busy[port]    = 0u;
        s_done_cb[port] = 0;
        return map_hal(h, st);
    }
    return BSP_OK;
}

bsp_err_e bsp_i2c_scan(bsp_i2c_port_e port, uint8_t *addrs, uint8_t max,
                       uint8_t *found, uint32_t timeout_ms)
{
    I2C_HandleTypeDef *h;
    uint8_t            a;
    uint8_t            n = 0u;

    if ((unsigned)port >= (unsigned)BSP_I2C_MAX) { return BSP_ERR_PARAM; }
    if (s_inited[port] == 0u)                     { return BSP_ERR_STATE; }
    if (s_busy[port] != 0u)                       { return BSP_ERR_BUSY; }
    if (addrs == 0 || found == 0 || max == 0u)    { return BSP_ERR_PARAM; }

    h = handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    *found = 0u;
    for (a = 0x08u; a <= 0x77u; a++) {
        if (HAL_I2C_IsDeviceReady(h, (uint16_t)a << 1, 2u, timeout_ms) == HAL_OK) {
            if (n < max) {
                addrs[n] = a;
                n++;
            }
        }
    }
    *found = n;
    return BSP_OK;
}

static void it_done(I2C_HandleTypeDef *h, bsp_err_e result)
{
    int              p;
    bsp_i2c_done_cb_t cb;

    p = port_of(h);
    if (p < 0) { return; }

    s_busy[p] = 0u;
    cb = s_done_cb[p];
    s_done_cb[p] = 0;
    if (cb != 0) { cb((bsp_i2c_port_e)p, result); }
}

void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    it_done(hi2c, BSP_OK);
}

void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    it_done(hi2c, BSP_OK);
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    it_done(hi2c, map_hal(hi2c, HAL_ERROR));
}
