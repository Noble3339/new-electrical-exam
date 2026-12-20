#include "bsp_err.h"

const char *bsp_err_str(bsp_err_e err)
{
    switch (err) {
    case BSP_OK:          return "OK";
    case BSP_ERR_PARAM:   return "PARAM";
    case BSP_ERR_STATE:   return "STATE";
    case BSP_ERR_TIMEOUT: return "TIMEOUT";
    case BSP_ERR_BUSY:    return "BUSY";
    case BSP_ERR_IO:      return "IO";
    case BSP_ERR_NODEV:   return "NODEV";
    case BSP_ERR_CHECK:   return "CHECK";
    default:              return "UNKNOWN";
    }
}
