#include "gamepad/ds3.h"
#include <string.h>

static bool equal_address(const gp_bt_address *a, const gp_bt_address *b)
{
    return memcmp(a->bytes, b->bytes, sizeof(a->bytes)) == 0;
}

bool gp_bt_address_valid(const gp_bt_address *address)
{
    const gp_bt_address zero = {{0}};
    const gp_bt_address broadcast = {{255, 255, 255, 255, 255, 255}};
    return address && !equal_address(address, &zero) && !equal_address(address, &broadcast);
}

/* Protocol reference: BlueZ 5.81 plugins/sixaxis.c; see docs/ds3.md.
 * Use the hidraw report-ID-inclusive representation. */
bool gp_ds3_decode_identity(const uint8_t *data, size_t size, gp_bt_address *address)
{
    gp_bt_address result;
    if (!data || !address || size < 17 || size > GP_DS3_F2_LENGTH || data[0] != 0xf2)
        return false;
    memcpy(result.bytes, data + 4, sizeof(result.bytes));
    if (!gp_bt_address_valid(&result))
        return false;
    *address = result;
    return true;
}

bool gp_ds3_decode_host(const uint8_t *data, size_t size, gp_bt_address *address)
{
    /* Only call this on the reply to an F5 request. Linux usbhid (hidraw)
     * and macOS IOKit both return the device's raw 8-byte payload, which
     * starts 01 00 rather than with the report ID, while the encoded SET
     * form starts f5 01. The host address is at offset 2 in every form.
     * Observed on a retail DS3 (webOS hidraw) and a 054c:0268 clone (IOKit). */
    if (!data || !address || size != GP_DS3_F5_LENGTH)
        return false;
    /* A blank or unusual previous host is still valuable backup evidence. */
    memcpy(address->bytes, data + 2, sizeof(address->bytes));
    return true;
}

bool gp_ds3_encode_host(const gp_bt_address *address, uint8_t data[GP_DS3_F5_LENGTH])
{
    if (!data || !gp_bt_address_valid(address))
        return false;
    data[0] = 0xf5;
    data[1] = 1;
    memcpy(data + 2, address->bytes, sizeof(address->bytes));
    return true;
}

void gp_ds3_activation(uint8_t data[GP_DS3_ACTIVATION_LENGTH])
{
    static const uint8_t report[] = {0xf4, 0x42, 0x03, 0, 0};
    if (data)
        memcpy(data, report, sizeof(report));
}

gp_ds3_result gp_ds3_inspect(const gp_ds3_io *io, gp_bt_address *controller,
                             gp_bt_address *host)
{
    gp_bt_address read_controller, read_host;
    uint8_t identity[GP_DS3_F2_LENGTH] = {0xf2};
    uint8_t previous[GP_DS3_F5_LENGTH] = {0xf5};
    int length;
    if (!io || !io->check_usb || !io->get_feature || !controller || !host)
        return GP_DS3_INVALID;
    if (!io->check_usb(io->context))
        return GP_DS3_UNSUPPORTED;
    length = io->get_feature(io->context, 0xf2, identity, sizeof(identity));
    if (length < 0 || !gp_ds3_decode_identity(identity, (size_t)length, &read_controller))
        return GP_DS3_READ_FAILED;
    if (!io->check_usb(io->context))
        return GP_DS3_CHANGED;
    length = io->get_feature(io->context, 0xf5, previous, sizeof(previous));
    if (length < 0 || !gp_ds3_decode_host(previous, (size_t)length, &read_host))
        return GP_DS3_READ_FAILED;
    if (!io->check_usb(io->context))
        return GP_DS3_CHANGED;
    *controller = read_controller;
    *host = read_host;
    return GP_DS3_OK;
}

gp_ds3_result gp_ds3_prepare(const gp_ds3_io *io, const gp_bt_address *target,
                            gp_ds3_pair_plan *plan)
{
    gp_ds3_result result;
    if (!plan)
        return GP_DS3_INVALID;
    memset(plan, 0, sizeof(*plan));
    if (!gp_bt_address_valid(target))
        return GP_DS3_INVALID;
    result = gp_ds3_inspect(io, &plan->controller, &plan->previous_host);
    if (result != GP_DS3_OK)
        return result;
    if (equal_address(target, &plan->controller))
        return GP_DS3_INVALID;
    plan->target_host = *target;
    plan->prepared = true;
    return GP_DS3_OK;
}

gp_ds3_result gp_ds3_commit(const gp_ds3_io *io, gp_ds3_pair_plan *plan, bool confirmed)
{
    gp_bt_address controller, host;
    uint8_t data[GP_DS3_F5_LENGTH];
    gp_ds3_result result;
    int written;
    if (!plan || !plan->prepared || !io || !io->set_feature || !io->save_backup)
        return GP_DS3_INVALID;
    if (!confirmed)
        return GP_DS3_CONFIRMATION_REQUIRED;
    plan->prepared = false;
    if (!gp_ds3_encode_host(&plan->target_host, data) ||
        equal_address(&plan->target_host, &plan->controller))
        return GP_DS3_INVALID;
    result = gp_ds3_inspect(io, &controller, &host);
    if (result != GP_DS3_OK)
        return result;
    if (!equal_address(&controller, &plan->controller) ||
        !equal_address(&host, &plan->previous_host))
        return GP_DS3_CHANGED;
    if (equal_address(&host, &plan->target_host))
        return GP_DS3_OK;
    if (!io->save_backup(io->context, plan))
        return GP_DS3_BACKUP_REQUIRED;
    /* Revalidate following backup I/O, before changing controller state. */
    result = gp_ds3_inspect(io, &controller, &host);
    if (result != GP_DS3_OK)
        return result;
    if (!equal_address(&controller, &plan->controller) ||
        !equal_address(&host, &plan->previous_host))
        return GP_DS3_CHANGED;
    written = io->set_feature(io->context, data, sizeof(data));
    result = gp_ds3_inspect(io, &controller, &host);
    if (result != GP_DS3_OK || !equal_address(&controller, &plan->controller))
        return GP_DS3_WRITE_UNCERTAIN;
    if (!equal_address(&host, &plan->target_host))
        return GP_DS3_VERIFY_FAILED;
    /* A verified desired host is sufficient even if write returned an
     * ambiguous transport result; never send a second write automatically. */
    (void)written;
    return GP_DS3_OK;
}
