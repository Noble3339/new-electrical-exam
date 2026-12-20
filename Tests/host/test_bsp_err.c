#include <stdio.h>
#include <string.h>

#include "bsp_err.h"

typedef struct {
    bsp_err_e err;
    const char *name;
} err_case_t;

int main(void)
{
    static const err_case_t cases[] = {
        { BSP_OK,          "OK"      },
        { BSP_ERR_PARAM,   "PARAM"   },
        { BSP_ERR_STATE,   "STATE"   },
        { BSP_ERR_TIMEOUT, "TIMEOUT" },
        { BSP_ERR_BUSY,    "BUSY"    },
        { BSP_ERR_IO,      "IO"      },
        { BSP_ERR_NODEV,   "NODEV"   },
        { BSP_ERR_CHECK,   "CHECK"   }
    };
    unsigned i;
    int failed = 0;

    for (i = 0u; i < (unsigned)(sizeof(cases) / sizeof(cases[0])); i++) {
        const char *got = bsp_err_str(cases[i].err);
        if (got == NULL || strcmp(got, cases[i].name) != 0) {
            printf("FAIL %d: got %s, want %s\n",
                   (int)cases[i].err, got ? got : "(null)", cases[i].name);
            failed++;
        } else {
            printf("PASS %d: %s\n", (int)cases[i].err, got);
        }
    }

    if (strcmp(bsp_err_str((bsp_err_e)12345), "UNKNOWN") != 0) {
        printf("FAIL unknown-value\n");
        failed++;
    } else {
        printf("PASS unknown-value: UNKNOWN\n");
    }

    if (failed != 0) {
        printf("%d test(s) failed\n", failed);
        return 1;
    }

    printf("all tests passed\n");
    return 0;
}
