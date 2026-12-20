#ifndef BSP_ERR_H
#define BSP_ERR_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BSP_OK          =  0,   /* success */
    BSP_ERR_PARAM   = -1,   /* bad parameter */
    BSP_ERR_STATE   = -2,   /* wrong state (not inited / already inited) */
    BSP_ERR_TIMEOUT = -3,   /* timeout waiting for bus/device */
    BSP_ERR_BUSY    = -4,   /* previous operation still in progress */
    BSP_ERR_IO      = -5,   /* lower-level I/O failure */
    BSP_ERR_NODEV   = -6,   /* device did not answer (NACK) */
    BSP_ERR_CHECK   = -7    /* data validation failed (format / range / CRC) */
} bsp_err_e;

/* Never returns NULL. Unknown values return "UNKNOWN". */
const char *bsp_err_str(bsp_err_e err);

#ifdef __cplusplus
}
#endif

#endif /* BSP_ERR_H */
