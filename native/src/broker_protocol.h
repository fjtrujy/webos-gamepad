#ifndef GP_BROKER_PROTOCOL_H
#define GP_BROKER_PROTOCOL_H
#include <stdbool.h>
#include <stddef.h>
#define GP_BROKER_MAX_REQUEST 4096
#define GP_BROKER_MAX_RESPONSE (256*1024)
#define GP_BROKER_MAX_ARGS 42
#define GP_BROKER_PROTOCOL_VERSION 2
/* Fixed versioned endpoint for the packaged unprivileged client. */
#define GP_BROKER_PILOT_NAME "wgp-pilot-7767700000000001"
/* Wire format: NUL-separated arguments, final NUL, no argv[0].
 * Empty frame = inventory. Recovery operations require an explicitly
 * recovery-enabled server and broker-owned consent. */
bool gp_broker_parse(char *data,size_t size,char **argv,int *argc);
bool gp_broker_encode(int argc,char **argv,char *data,size_t *size);
#endif
