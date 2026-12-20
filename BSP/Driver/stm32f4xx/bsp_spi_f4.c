#include "bsp_spi.h"
#include "spi.h"

static uint8_t           s_inited[BSP_SPI_MAX];
static uint8_t           s_busy[BSP_SPI_MAX];
static bsp_spi_done_cb_t s_done_cb[BSP_SPI_MAX];

static SPI_HandleTypeDef *handle_of(bsp_spi_port_e port)
{
    switch (port) {
    case BSP_SPI_1: return &hspi2;   /* C board user SPI: PB12=CS, PB13=SCK, PB14=MISO, PB15=MOSI */
    default:        return 0;
    }
}

static int port_of(SPI_HandleTypeDef *h)
{
    if (h == &hspi2) { return (int)BSP_SPI_1; }
    return -1;
}

static bsp_err_e map_hal(HAL_StatusTypeDef st)
{
    if (st == HAL_OK)      { return BSP_OK; }
    if (st == HAL_BUSY)    { return BSP_ERR_BUSY; }
    if (st == HAL_TIMEOUT) { return BSP_ERR_TIMEOUT; }
    return BSP_ERR_IO;
}

/*
 * Pick the closest prescaler whose SCK does not exceed the requested rate.
 * SPI2 sits on APB1, so the source clock is PCLK1 (42 MHz on the C board).
 */
static uint32_t prescaler_of(uint32_t pclk_hz, uint32_t clock_hz)
{
    static const uint32_t psc[8] = {
        SPI_BAUDRATEPRESCALER_2,   SPI_BAUDRATEPRESCALER_4,
        SPI_BAUDRATEPRESCALER_8,   SPI_BAUDRATEPRESCALER_16,
        SPI_BAUDRATEPRESCALER_32,  SPI_BAUDRATEPRESCALER_64,
        SPI_BAUDRATEPRESCALER_128, SPI_BAUDRATEPRESCALER_256
    };
    uint8_t i;

    for (i = 0u; i < 8u; i++) {
        if ((pclk_hz / (2u << i)) <= clock_hz) { return psc[i]; }
    }
    return psc[7];
}

static uint32_t polarity_of(bsp_spi_mode_e mode)
{
    return (mode == BSP_SPI_MODE_2 || mode == BSP_SPI_MODE_3) ?
           SPI_POLARITY_HIGH : SPI_POLARITY_LOW;
}

static uint32_t phase_of(bsp_spi_mode_e mode)
{
    return (mode == BSP_SPI_MODE_1 || mode == BSP_SPI_MODE_3) ?
           SPI_PHASE_2EDGE : SPI_PHASE_1EDGE;
}

bsp_err_e bsp_spi_init(bsp_spi_port_e port, const bsp_spi_cfg_t *cfg)
{
    SPI_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_SPI_MAX || cfg == 0) { return BSP_ERR_PARAM; }
    if (cfg->clock_hz == 0u)                                  { return BSP_ERR_PARAM; }
    if ((unsigned)cfg->mode >= (unsigned)BSP_SPI_MODE_MAX ||
        (unsigned)cfg->bit_order >= (unsigned)BSP_SPI_BIT_ORDER_MAX) {
        return BSP_ERR_PARAM;
    }
    if (s_busy[port] != 0u) { return BSP_ERR_BUSY; }

    h = handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    if (s_inited[port] != 0u) {
        if (HAL_SPI_DeInit(h) != HAL_OK) { return BSP_ERR_IO; }
        s_inited[port] = 0u;
    }

    h->Init.Mode              = SPI_MODE_MASTER;
    h->Init.Direction         = SPI_DIRECTION_2LINES;
    h->Init.DataSize          = SPI_DATASIZE_8BIT;
    h->Init.CLKPolarity       = polarity_of(cfg->mode);
    h->Init.CLKPhase          = phase_of(cfg->mode);
    h->Init.NSS               = SPI_NSS_SOFT;
    h->Init.BaudRatePrescaler = prescaler_of(HAL_RCC_GetPCLK1Freq(), cfg->clock_hz);
    h->Init.FirstBit          = (cfg->bit_order == BSP_SPI_LSB_FIRST) ?
                                SPI_FIRSTBIT_LSB : SPI_FIRSTBIT_MSB;
    h->Init.TIMode            = SPI_TIMODE_DISABLE;
    h->Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;
    h->Init.CRCPolynomial     = 7u;

    if (HAL_SPI_Init(h) != HAL_OK) { return BSP_ERR_IO; }

    /* CS is a plain GPIO output owned by this driver; keep it idle high. */
    (void)HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);

    s_inited[port]  = 1u;
    s_busy[port]    = 0u;
    s_done_cb[port] = 0;
    return BSP_OK;
}

bsp_err_e bsp_spi_deinit(bsp_spi_port_e port)
{
    SPI_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_SPI_MAX) { return BSP_ERR_PARAM; }
    if (s_inited[port] == 0u)                     { return BSP_ERR_STATE; }
    if (s_busy[port] != 0u)                       { return BSP_ERR_BUSY; }

    h = handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    if (HAL_SPI_DeInit(h) != HAL_OK) { return BSP_ERR_IO; }
    s_inited[port] = 0u;
    return BSP_OK;
}

bsp_err_e bsp_spi_select(bsp_spi_port_e port)
{
    if ((unsigned)port >= (unsigned)BSP_SPI_MAX) { return BSP_ERR_PARAM; }
    if (s_inited[port] == 0u)                     { return BSP_ERR_STATE; }
    if (port != BSP_SPI_1)                        { return BSP_ERR_PARAM; }

    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);
    return BSP_OK;
}

bsp_err_e bsp_spi_deselect(bsp_spi_port_e port)
{
    if ((unsigned)port >= (unsigned)BSP_SPI_MAX) { return BSP_ERR_PARAM; }
    if (s_inited[port] == 0u)                     { return BSP_ERR_STATE; }
    if (port != BSP_SPI_1)                        { return BSP_ERR_PARAM; }

    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
    return BSP_OK;
}

static bsp_err_e check_idle(bsp_spi_port_e port)
{
    if ((unsigned)port >= (unsigned)BSP_SPI_MAX) { return BSP_ERR_PARAM; }
    if (s_inited[port] == 0u)                     { return BSP_ERR_STATE; }
    if (s_busy[port] != 0u)                       { return BSP_ERR_BUSY; }
    return BSP_OK;
}

bsp_err_e bsp_spi_transfer(bsp_spi_port_e port, const uint8_t *tx,
                           uint8_t *rx, uint16_t len, uint32_t timeout_ms)
{
    SPI_HandleTypeDef *h;
    bsp_err_e          ret;

    ret = check_idle(port);
    if (ret != BSP_OK) { return ret; }
    if (len == 0u || (tx == 0 && rx == 0)) { return BSP_ERR_PARAM; }

    h = handle_of(port);
    if (tx != 0 && rx != 0) {
        return map_hal(HAL_SPI_TransmitReceive(h, (uint8_t *)tx, rx, len, timeout_ms));
    }
    if (tx != 0) {
        return map_hal(HAL_SPI_Transmit(h, (uint8_t *)tx, len, timeout_ms));
    }
    return map_hal(HAL_SPI_Receive(h, rx, len, timeout_ms));
}

bsp_err_e bsp_spi_transfer_it(bsp_spi_port_e port, const uint8_t *tx,
                              uint8_t *rx, uint16_t len, bsp_spi_done_cb_t cb)
{
    SPI_HandleTypeDef *h;
    HAL_StatusTypeDef  st;
    bsp_err_e          ret;

    ret = check_idle(port);
    if (ret != BSP_OK) { return ret; }
    if (len == 0u || (tx == 0 && rx == 0)) { return BSP_ERR_PARAM; }

    h = handle_of(port);
    s_busy[port]    = 1u;
    s_done_cb[port] = cb;

    if (tx != 0 && rx != 0) {
        st = HAL_SPI_TransmitReceive_IT(h, (uint8_t *)tx, rx, len);
    } else if (tx != 0) {
        st = HAL_SPI_Transmit_IT(h, (uint8_t *)tx, len);
    } else {
        st = HAL_SPI_Receive_IT(h, rx, len);
    }

    if (st != HAL_OK) {
        s_busy[port]    = 0u;
        s_done_cb[port] = 0;
        return map_hal(st);
    }
    return BSP_OK;
}

static void async_done(SPI_HandleTypeDef *h, bsp_err_e result)
{
    int              p;
    bsp_spi_done_cb_t cb;

    p = port_of(h);
    if (p < 0) { return; }

    s_busy[p] = 0u;
    cb = s_done_cb[p];
    s_done_cb[p] = 0;
    if (cb != 0) { cb((bsp_spi_port_e)p, result); }
}

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
    async_done(hspi, BSP_OK);
}

void HAL_SPI_RxCpltCallback(SPI_HandleTypeDef *hspi)
{
    async_done(hspi, BSP_OK);
}

void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi)
{
    async_done(hspi, BSP_OK);
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
    async_done(hspi, BSP_ERR_IO);
}
