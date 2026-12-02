#ifndef GP_DS3_BT_LEDGER_H
#define GP_DS3_BT_LEDGER_H

#include <stdbool.h>
#include "ds3_bt_recovery.h"

/* One model-wide driver registration attempt per boot, irrespective of
 * controller address, HID instance or broker restart. False means denied
 * or uncertain; no attempt marker is ever removed by this code. */
bool gp_linux_ds3_bt_reserve_attempt(void);

/* Private Linux fixture seam; live wrapper uses only /tmp. The caller must
 * supply a root-owned sticky tmpfs directory FD. No IPC-supplied path. */
bool gp_ds3_bt_reserve_at(int parent);
/* A distinct, newly connected kernel instance may be activated without
 * repeating the model-wide registration. Both paths consume this marker. */
bool gp_linux_ds3_bt_reserve_activation(const gp_ds3_bt_candidate *);
bool gp_ds3_bt_reserve_activation_at(int parent,const gp_ds3_bt_candidate *);

#endif
