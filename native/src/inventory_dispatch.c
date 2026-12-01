#include "inventory_dispatch.h"

#include "gamepad/inventory.h"
#include "gamepad/snapshot.h"
#include "gamepad/ds3_usb.h"
#include "gamepad/capabilities.h"
#include "gamepad/observation.h"
#include "gamepad/xinput_session.h"

#include <limits.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>

bool gp_inventory_input_paths_available(const char *events,const char *sysfs)
{
    struct stat s;
    return events&&sysfs&&!stat(events,&s)&&S_ISDIR(s.st_mode)&&
        !stat(sysfs,&s)&&S_ISDIR(s.st_mode);
}

static int report_error(FILE *out, gp_snapshot_result result)
{
    const char *reason = "Could not read controller state";
    switch (result) {
    case GP_SNAPSHOT_INVALID: reason = "Invalid controller selection"; break;
    case GP_SNAPSHOT_GONE: reason = "Controller changed or disconnected"; break;
    case GP_SNAPSHOT_PERMISSION: reason = "Input device permission denied"; break;
    case GP_SNAPSHOT_UNSUPPORTED: reason = "Unsupported controller capabilities"; break;
    default: break;
    }
    fprintf(out, "{\"returnValue\":false,\"errorCode\":%u,\"errorText\":\"%s\"}\n",
           (unsigned)result + 10u, reason);
    return 0;
}

static bool u16_arg(const char *value, uint16_t *out)
{
    unsigned long number;
    size_t length = strlen(value), i;
    if (!length || length > 5)
        return false;
    for (i = 0; i < length; ++i)
        if (value[i] < '0' || value[i] > '9')
            return false;
    number = strtoul(value, NULL, 10);
    if (number > UINT16_MAX)
        return false;
    *out = (uint16_t)number;
    return true;
}

static bool string_arg(char *dest, size_t capacity, const char *value)
{
    if (strlen(value) >= capacity)
        return false;
    strcpy(dest, value);
    return true;
}

static gp_result load_inventory(gp_device *devices, size_t *count)
{
    gp_result result;
    FILE *input = fopen("/proc/bus/input/devices", "r");
    if (!input)
        return GP_IO_ERROR;
    result = gp_inventory_read(input, sizeof(unsigned long) * CHAR_BIT,
                               devices, GP_MAX_DEVICES, count);
    fclose(input);
    return result;
}

gp_snapshot_result gp_inventory_select(int argc,char **argv,gp_device *selected)
{
    gp_device devices[GP_MAX_DEVICES],wanted={0};
    size_t count;
    if(argc<11||!argv||!selected||
        !string_arg(wanted.event,sizeof wanted.event,argv[2])||
        !u16_arg(argv[3],&wanted.bus)||!u16_arg(argv[4],&wanted.vendor)||
        !u16_arg(argv[5],&wanted.product)||!u16_arg(argv[6],&wanted.version)||
        !string_arg(wanted.name,sizeof wanted.name,argv[7])||
        !string_arg(wanted.unique,sizeof wanted.unique,argv[8])||
        !string_arg(wanted.physical,sizeof wanted.physical,argv[9])||
        !string_arg(wanted.sysfs,sizeof wanted.sysfs,argv[10])||!wanted.sysfs[0])return GP_SNAPSHOT_INVALID;
    if(load_inventory(devices,&count)!=GP_OK)return GP_SNAPSHOT_IO;
    return gp_inventory_unique_match(&wanted,devices,count,selected)?GP_SNAPSHOT_OK:GP_SNAPSHOT_GONE;
}

int gp_inventory_dispatch(FILE *out, int argc, char **argv)
{
    gp_device devices[GP_MAX_DEVICES];
    gp_device selected = {0};
    size_t count;
    gp_device matched;
    gp_result result;
    bool inspect_ds3 = argc > 1 && strcmp(argv[1], "--ds3-inspect") == 0;
    bool capabilities = argc > 1 && strcmp(argv[1], "--capabilities") == 0;
    bool observe = argc > 1 && strcmp(argv[1], "--observe") == 0;
    bool xinput_inspect = argc > 1 && strcmp(argv[1], "--xinput-inspect") == 0;
    bool xinput_activate = argc > 1 && strcmp(argv[1], "--xinput-activate") == 0;
    if (argc != 1 && (argc != (xinput_activate ? 12 : 11) || (!inspect_ds3 && !capabilities && !observe && !xinput_inspect && !xinput_activate && strcmp(argv[1], "--snapshot") != 0) ||
        !string_arg(selected.event, sizeof(selected.event), argv[2]) ||
        !u16_arg(argv[3], &selected.bus) || !u16_arg(argv[4], &selected.vendor) ||
        !u16_arg(argv[5], &selected.product) || !u16_arg(argv[6], &selected.version) ||
        !string_arg(selected.name, sizeof(selected.name), argv[7]) ||
        !string_arg(selected.unique, sizeof(selected.unique), argv[8]) ||
        !string_arg(selected.physical, sizeof(selected.physical), argv[9]) ||
        !string_arg(selected.sysfs, sizeof(selected.sysfs), argv[10]) || !selected.sysfs[0] ||
        (xinput_activate && (!argv[11][0] || strlen(argv[11]) >= GP_XINPUT_INSTANCE_SIZE))))
        return report_error(out, GP_SNAPSHOT_INVALID);
    result = load_inventory(devices, &count);
    if (result != GP_OK) {
        fprintf(stderr, "Input inventory failed (%d)\n", result);
        return 1;
    }
    if (argc == 1)
        return gp_inventory_json(out, devices, count) == GP_OK ? 0 : 1;
    if (!gp_inventory_unique_match(&selected,devices,count,&matched))
        return report_error(out,GP_SNAPSHOT_GONE);
    /* A retail service jail may expose procfs inventory but omit both
     * kernel input trees. Distinguish that environment from removal of
     * one selected controller. Never relax the native identity checks. */
    if (!inspect_ds3 && !capabilities && !xinput_inspect && !xinput_activate &&
        !gp_inventory_input_paths_available("/dev/input","/sys/class/input")) {
        fputs("{\"returnValue\":false,\"errorCode\":13,\"errorText\":\"Native input paths unavailable in service environment; check read-only broker status\"}\n",out);
        return ferror(out)?1:0;
    }
    {
        gp_snapshot state;
        gp_ds3_usb_info usb_info;
        gp_capabilities caps;
        gp_observation observation;
        gp_snapshot_result sampled;
        if (xinput_inspect) {
            gp_xinput_session_info info;
            sampled = gp_linux_xinput_inspect(&matched, &info);
            if (sampled != GP_SNAPSHOT_OK) return report_error(out, sampled);
            fprintf(out, "{\"returnValue\":true,\"instance\":\"%s\",\"attempted\":%s}\n",info.instance,info.attempted?"true":"false");
            return 0;
        }
        if (xinput_activate) {
            gp_xinput_init_result activation;
            sampled = gp_linux_xinput_activate(&matched,argv[11],&activation);
            if (sampled != GP_SNAPSHOT_OK) return report_error(out, sampled);
            fprintf(out, "{\"returnValue\":true,\"status\":\"%s\"}\n",
                activation==GP_XINPUT_INIT_OK?"transferred":activation==GP_XINPUT_INIT_ALREADY_ATTEMPTED?"already-attempted":"uncertain");
            return 0;
        }
        sampled = observe ? gp_linux_observe(&matched, &observation) :
            capabilities ? gp_read_capabilities("/sys", &matched, &caps) :
            inspect_ds3 ? gp_linux_ds3_inspect(&matched, &usb_info) :
            gp_linux_snapshot(&matched, &state);
        if (sampled != GP_SNAPSHOT_OK)
            return report_error(out, sampled);
        if (capabilities) {
            gp_snapshot_result feedback = gp_linux_feedback(&matched, &caps.feedback);
            if (feedback == GP_SNAPSHOT_GONE) return report_error(out, feedback);
            /* Preserve independently verified battery/LED data if evdev
             * capability inspection is unsupported or inaccessible. */
        }
        /* Discard samples if the kernel's instance changed during the read.
         * Never interpret the sysfs string as a caller-controlled pathname. */
        if (load_inventory(devices, &count) != GP_OK)
            return report_error(out, GP_SNAPSHOT_IO);
        if (gp_inventory_unique_match(&selected,devices,count,NULL))
            return (observe ? gp_observation_json(out, &observation) :
                    capabilities ? gp_capabilities_json(out, &caps) :
                    inspect_ds3 ? gp_ds3_usb_json(out, &usb_info) :
                    gp_snapshot_json(out, &state)) ? 0 : 1;
        return report_error(out, GP_SNAPSHOT_GONE);
    }
}
