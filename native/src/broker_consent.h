#ifndef GP_BROKER_CONSENT_H
#define GP_BROKER_CONSENT_H
#include "gamepad/observation.h"
#include "gamepad/xinput_session.h"
#include <stdint.h>

#define GP_BROKER_INSPECTION_MS 60000
#define GP_BROKER_QUIET_MS 5000

/* Broker-owned consent, never deserialized from a client. One pending
 * verified selection. Monotonic time is supplied by the server. */
typedef struct {
    bool pending, quiet;
    gp_device device;
    char instance[GP_XINPUT_INSTANCE_SIZE];
    int64_t inspected_at, observed_at;
    gp_snapshot baseline;
} gp_broker_consent;

void gp_broker_consent_clear(gp_broker_consent *state);
bool gp_broker_consent_inspect(gp_broker_consent *state, const gp_device *device,
    const gp_xinput_session_info *info, int64_t now);
bool gp_broker_consent_observe(gp_broker_consent *state, const gp_device *device,
    const gp_xinput_session_info *info, const gp_observation *observation, int64_t now);
/* Consume before entering the native transfer path, even if it fails.
 * Current verified instance must be obtained independently by broker. */
bool gp_broker_consent_consume(gp_broker_consent *state, const gp_device *device,
    const gp_xinput_session_info *info, const char *requested_instance,
    bool confirmed, bool actuated, int64_t now);
#endif
