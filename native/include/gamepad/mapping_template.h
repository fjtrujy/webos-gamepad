#ifndef GAMEPAD_MAPPING_TEMPLATE_H
#define GAMEPAD_MAPPING_TEMPLATE_H
#include "gamepad/mapping.h"

/* Explicit, editable suggestions matching the app's Linux layout policy.
 * Reported model IDs are not authenticity checks. Unknown or ambiguous
 * layouts are rejected; never infer a trigger or pressure axis from a
 * name. This does not open devices, apply mappings or assign players. */
typedef enum {
    GP_TEMPLATE_NONE=0,GP_TEMPLATE_STANDARD_LINUX,GP_TEMPLATE_LEGACY_DS3_USB,
    GP_TEMPLATE_LEGACY_DS3_MTK_BT
} gp_mapping_template;
gp_mapping_template gp_mapping_suggest(const gp_device *,const gp_snapshot *,gp_mapping *);
#endif
