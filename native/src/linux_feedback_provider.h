#ifndef GP_LINUX_FEEDBACK_PROVIDER_H
#define GP_LINUX_FEEDBACK_PROVIDER_H
#include "feedback_group.h"
/* Private provider for a future explicitly authorized physical pilot.
 * Default-off adapter gate remains authoritative. No broker IPC route. */
gp_feedback_provider gp_linux_feedback_provider(void);
#endif
