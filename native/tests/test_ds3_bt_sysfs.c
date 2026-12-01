#define _XOPEN_SOURCE 700
#include "ds3_bt_recovery.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);} }while(0)
static const char first[]="0005:054C:0268.0001",second[]="0005:054C:0268.0002";
static const char text[]="HID_ID=0005:0000054C:00000268\nHID_NAME=MTK HID\n"
    "HID_PHYS=02:11:22:33:44:55\nHID_UNIQ=55:44:33:22:11:02\n";
static char root[]="/tmp/wgp-ds3-bt-XXXXXX";
static void path(char out[512],const char *suffix,const char *name)
{
    CHECK(strlen(root)+strlen(suffix)+strlen(name)<512);
    strcpy(out,root);strcat(out,suffix);strcat(out,name);
}
static void directory(const char *suffix)
{char p[512];path(p,suffix,"");CHECK(!mkdir(p,0700));}
static void remove_directory(const char *suffix)
{char p[512];path(p,suffix,"");CHECK(!rmdir(p));}
static void write_meta(const char *name,const char *data)
{
    char p[512];FILE *f;path(p,"/devices/virtual/misc/uhid/",name);strcat(p,"/uevent");
    f=fopen(p,"w");CHECK(f&&fputs(data,f)>=0&&!fclose(f));
}
static void add(const char *name)
{
    char p[512],link[512];path(p,"/devices/virtual/misc/uhid/",name);CHECK(!mkdir(p,0700));
    write_meta(name,text);path(link,"/bus/hid/devices/",name);CHECK(!symlink(p,link));
}
static void remove_candidate(const char *name)
{
    char p[512];path(p,"/bus/hid/devices/",name);CHECK(!unlink(p));
    path(p,"/devices/virtual/misc/uhid/",name);strcat(p,"/uevent");CHECK(!unlink(p));
    path(p,"/devices/virtual/misc/uhid/",name);CHECK(!rmdir(p));
}
int main(void)
{
    gp_ds3_bt_candidate rows[GP_DS3_BT_MAX],original;size_t n;
    char p[512],driver[512],link[512],attribute[512],request[32];FILE *f;
    CHECK(mkdtemp(root));
    directory("/bus");directory("/bus/hid");directory("/bus/hid/devices");
    directory("/bus/hid/drivers");directory("/bus/hid/drivers/hid-generic");
    directory("/devices");directory("/devices/virtual");directory("/devices/virtual/misc");directory("/devices/virtual/misc/uhid");
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,GP_DS3_BT_MAX,&n)==GP_OK&&!n);
    add(first);
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,GP_DS3_BT_MAX,&n)==GP_OK&&n==1&&rows[0].driver==GP_DS3_BT_UNBOUND);
    original=rows[0];
    path(driver,"/bus/hid/drivers/","hid-generic");
    path(attribute,"/bus/hid/drivers/hid-generic/","new_id");
    CHECK(!gp_linux_ds3_bt_bind_at(root,&original)); /* No attribute. */
    CHECK(!symlink("/dev/null",attribute));CHECK(!gp_linux_ds3_bt_bind_at(root,&original));CHECK(!unlink(attribute));
    f=fopen(attribute,"w");CHECK(f&&!fclose(f));CHECK(!chmod(attribute,0600));
    add(second);CHECK(!gp_linux_ds3_bt_bind_at(root,&original));remove_candidate(second);
    {gp_ds3_bt_candidate stale=original;stale.inode++;CHECK(!gp_linux_ds3_bt_bind_at(root,&stale));}
    f=fopen(attribute,"r");CHECK(f&&fgetc(f)==EOF&&!fclose(f));
    CHECK(gp_linux_ds3_bt_bind_at(root,&original));
    f=fopen(attribute,"r");CHECK(f&&fgets(request,sizeof request,f)&&!strcmp(request,"0005 054c 0268\n")&&fgetc(f)==EOF&&!fclose(f));
    path(p,"/devices/virtual/misc/uhid/",first);strcat(p,"/driver");CHECK(!symlink(driver,p));
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,GP_DS3_BT_MAX,&n)==GP_OK&&n==1&&rows[0].driver==GP_DS3_BT_GENERIC);
    CHECK(gp_ds3_bt_same(&original,&rows[0]));CHECK(!gp_linux_ds3_bt_bind_at(root,&original));CHECK(!unlink(p));
    path(link,"/bus/hid/devices/","0003:054C:0268.0003");CHECK(!symlink("/nonexistent",link));
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,GP_DS3_BT_MAX,&n)==GP_OK&&n==1);CHECK(!unlink(link));
    add(second);
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,GP_DS3_BT_MAX,&n)==GP_OK&&n==2);
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,1,&n)==GP_CAPACITY_EXCEEDED&&!n&&!rows[0].instance[0]);
    write_meta(second,"HID_ID=0005:0000054C:00000268\n");
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,GP_DS3_BT_MAX,&n)==GP_IO_ERROR&&!n);
    remove_candidate(second);
    path(link,"/bus/hid/devices/",second);CHECK(!symlink(driver,link));
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,GP_DS3_BT_MAX,&n)==GP_IO_ERROR&&!n);CHECK(!unlink(link));
    path(link,"/bus/hid/devices/","0005:054C:0268.invalid");CHECK(!symlink(driver,link));
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,GP_DS3_BT_MAX,&n)==GP_IO_ERROR&&!n);CHECK(!unlink(link));
    remove_candidate(first);
    CHECK(gp_linux_ds3_bt_scan_at(root,rows,GP_DS3_BT_MAX,&n)==GP_OK&&!n);
    remove_directory("/devices/virtual/misc/uhid");remove_directory("/devices/virtual/misc");
    remove_directory("/devices/virtual");remove_directory("/devices");
    CHECK(!unlink(attribute));remove_directory("/bus/hid/drivers/hid-generic");remove_directory("/bus/hid/drivers");
    remove_directory("/bus/hid/devices");remove_directory("/bus/hid");remove_directory("/bus");CHECK(!rmdir(root));
    puts("DS3 Bluetooth sysfs: unbound detection, driver transition, complete inventory and fail-closed fixtures verified");
    return 0;
}
