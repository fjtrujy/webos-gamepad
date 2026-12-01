#ifndef GP_LINUX_FEEDBACK_PROVIDER_H
#define GP_LINUX_FEEDBACK_PROVIDER_H
#include "feedback_group.h"
#include "feedback_pilot.h"
/* Private provider for a future explicitly authorized physical pilot.
 * Default-off adapter gate remains authoritative. No broker IPC route. */
gp_feedback_provider gp_linux_feedback_provider(void);
/* Read-only exact-instance fingerprint and advertised features. Does not
 * prove write permission or physical feedback. No IPC route. */
gp_snapshot_result gp_linux_feedback_inspect(void *,const gp_device *,gp_feedback_inspection *);
#endif
