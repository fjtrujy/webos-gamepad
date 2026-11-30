#ifndef GAMEPAD_XINPUT_LEDGER_H
#define GAMEPAD_XINPUT_LEDGER_H
#include <stdbool.h>
#define GP_XINPUT_LEDGER_LIMIT 128
typedef enum {
    GP_LEDGER_CLEAR, GP_LEDGER_USED, GP_LEDGER_RESERVED, GP_LEDGER_ERROR
} gp_ledger_result;
/* Operate on a private owned directory FD. Reserve atomically; never
 * remove entries or reuse a consumed attempt during this boot. */
gp_ledger_result gp_xinput_ledger(int directory, const char *instance, bool reserve);
/* A boot-volatile parent must be root-owned sticky tmpfs. */
bool gp_xinput_ledger_parent_safe(int directory);
#endif
