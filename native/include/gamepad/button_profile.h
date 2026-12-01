#ifndef GAMEPAD_BUTTON_PROFILE_H
#define GAMEPAD_BUTTON_PROFILE_H
#include "gamepad/mapping.h"

#define GP_BUTTON_PROFILE_MAX 1024
typedef struct {
    char address[18];
    uint16_t bus, vendor, product, version;
    uint16_t codes[GP_MAX_BUTTONS];
    size_t code_count;
    gp_mapping mapping;
} gp_button_profile;

/* Strict WGP-BUTTONS-1 text interchange, no filesystem access.
 * The caller supplies an explicit profile selected for one controller.
 * Reject unknown versions, duplicate assignments, invalid identities,
 * noncanonical numbers and trailing data. */
bool gp_button_profile_parse(const char *text, size_t size, gp_button_profile *out);
/* Verify reported address, model, transport and exact button set before
 * applying. Caller must separately resolve live identity conflicts. */
bool gp_button_profile_map(const gp_button_profile *profile, const gp_device *device,
    const gp_snapshot *snapshot, gp_mapped_state *out);

/* WGP-PAD-1 extends the button-only format with explicit logical axis
 * bindings and a suggested player reservation (0 unassigned, 1..4).
 * WGP-PAD-2 adds explicit digital hat roles 6/7; at least one required.
 * No player assignment or hardware action is performed by parsing. */
typedef struct {
    gp_button_profile controls;
    unsigned player;
} gp_controller_profile;
bool gp_controller_profile_parse(const char *text, size_t size, gp_controller_profile *out);
bool gp_controller_profile_map(const gp_controller_profile *profile, const gp_device *device,
    const gp_snapshot *snapshot, gp_mapped_state *out);

/* WGP-SESSION-1: anonymous model and complete capability schema, not a
 * device identity or player reservation. Caller explicitly selects the
 * live interface; identical devices may require physical verification. */
#define GP_SESSION_PROFILE_MAX 4096
typedef struct {
    uint16_t bus, vendor, product, version;
    gp_snapshot schema;
    gp_mapping mapping;
} gp_session_profile;
bool gp_session_profile_parse(const char *,size_t,gp_session_profile *);
bool gp_session_profile_map(const gp_session_profile *,const gp_device *,const gp_snapshot *,gp_mapped_state *);
#endif
