#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#include "gamepad/capabilities.h"
#include "auxiliary_internal.h"
#include "gamepad/ds3_leds.h"
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static bool component(const char *name)
{
    return name && *name && strcmp(name, ".") && strcmp(name, "..") &&
        !strchr(name, '/') && strlen(name) <= 255;
}

static bool parent_path(const gp_device *device, char *out, size_t size)
{
    const char *suffix, *p;
    size_t n;
    if (!device || (device->bus != 3 && device->bus != 5) ||
        !memchr(device->sysfs, 0, sizeof(device->sysfs)) ||
        strncmp(device->sysfs, "/devices/", 9) ||
        strstr(device->sysfs, "/../") || strstr(device->sysfs, "/./") ||
        strstr(device->sysfs, "//"))
        return false;
    suffix = strstr(device->sysfs, "/input/input");
    if (!suffix || !suffix[12])
        return false;
    for (p = suffix + 12; *p; ++p)
        if (*p < '0' || *p > '9') return false;
    n = (size_t)(suffix - device->sysfs);
    if (n >= size) return false;
    memcpy(out, device->sysfs, n);
    out[n] = 0;
    return true;
}

/* Only exact, direct instance-owned class children; never traverse another
 * HID parent, USB sibling, system battery, or an arbitrary symlink. */
static bool owned_child(const char *resolved, const char *parent, const char *kind)
{
    size_t n = strlen(parent), k = strlen(kind);
    return !strncmp(resolved, parent, n) && resolved[n] == '/' &&
        !strncmp(resolved + n + 1, kind, k) && resolved[n + 1 + k] == '/' &&
        component(resolved + n + k + 2);
}

static bool read_attribute(const char *dir, const char *name, char *out, size_t size,bool empty)
{
    char path[PATH_MAX], resolved[PATH_MAX];
    FILE *file;
    size_t n;
    if (snprintf(path, sizeof(path), "%s/%s", dir, name) >= (int)sizeof(path) ||
        !realpath(path, resolved) || strcmp(path, resolved)) return false;
    file = fopen(path, "r");
    if (!file) return false;
    n = fread(out, 1, size - 1, file);
    if (ferror(file) || fgetc(file) != EOF || (!empty&&!n) || memchr(out, 0, n)) {
        fclose(file);
        return false;
    }
    fclose(file);
    if (n&&out[n - 1] == '\n') --n;
    out[n] = 0;
    return empty||n>0;
}
static bool attribute(const char *dir,const char *name,char *out,size_t size)
{return read_attribute(dir,name,out,size,false);}

static int number(const char *text, int max)
{
    unsigned long value;
    const char *p;
    if (!*text) return -1;
    for (p = text; *p; ++p) if (*p < '0' || *p > '9') return -1;
    errno = 0;
    value = strtoul(text, NULL, 10);
    return errno || value > (unsigned long)max ? -1 : (int)value;
}

static gp_charge_status charge(const char *text)
{
    if (!strcmp(text, "Charging")) return GP_CHARGE_CHARGING;
    if (!strcmp(text, "Discharging")) return GP_CHARGE_DISCHARGING;
    if (!strcmp(text, "Full")) return GP_CHARGE_FULL;
    if (!strcmp(text, "Not charging")) return GP_CHARGE_NOT_CHARGING;
    return GP_CHARGE_UNKNOWN;
}

/* Missing present is supported by legacy drivers. An exported but
 * malformed, unreadable or aliased attribute is not affirmative. */
static bool pack_available(const char *dir)
{
    char path[PATH_MAX],buf[64];struct stat st;
    if(snprintf(path,sizeof path,"%s/present",dir)>=(int)sizeof path)return false;
    if(lstat(path,&st))return errno==ENOENT;
    return S_ISREG(st.st_mode)&&attribute(dir,"present",buf,sizeof buf)&&number(buf,1)==1;
}

static bool scan(const char *root, const char *parent, const char *kind, gp_capabilities *out)
{
    char dir[PATH_MAX], link[PATH_MAX], resolved[PATH_MAX], buf[64];
    struct dirent *entry;
    unsigned visited = 0, batteries = 0;
    bool battery = !strcmp(kind, "power_supply"), ok = true;
    DIR *d;
    if (snprintf(dir, sizeof(dir), "%s/class/%s", root, kind) >= (int)sizeof(dir))
        return false;
    d = opendir(dir);
    if (!d) return errno == ENOENT;
    for (;;) {
        errno = 0;
        entry = readdir(d);
        if (!entry) { if (errno) ok = false; break; }
        if (++visited > 256) { ok = false; break; }
        if (!component(entry->d_name) ||
            snprintf(link, sizeof(link), "%s/%s", dir, entry->d_name) >= (int)sizeof(link) ||
            !realpath(link, resolved) || !owned_child(resolved, parent, kind))
            continue;
        if (battery) {
            if (!attribute(resolved, "type", buf, sizeof(buf)) || strcmp(buf, "Battery")) continue;
            ++batteries;
            out->battery_present = true;
            if(pack_available(resolved)){
                out->capacity = attribute(resolved, "capacity", buf, sizeof(buf)) ? number(buf, 100) : -1;
                out->charge = attribute(resolved, "status", buf, sizeof(buf)) ? charge(buf) : GP_CHARGE_UNKNOWN;
            }else{out->capacity=-1;out->charge=GP_CHARGE_UNKNOWN;}
            /* A pack can disappear while attributes are sampled. */
            if (!pack_available(resolved)) {
                out->capacity = -1; out->charge = GP_CHARGE_UNKNOWN;
            }
        } else {
            int max, current;
            max = attribute(resolved, "max_brightness", buf, sizeof(buf)) ? number(buf, INT_MAX) : -1;
            current = attribute(resolved, "brightness", buf, sizeof(buf)) ? number(buf, INT_MAX) : -1;
            if (max > 0 && current >= 0 && current <= max) ++out->leds;
        }
    }
    closedir(d);
    if (batteries > 1) { out->capacity = -1; out->charge = GP_CHARGE_UNKNOWN; }
    return ok;
}

static gp_snapshot_result read_playstation_versions(const char *,const gp_device *,gp_playstation_versions *);

gp_snapshot_result gp_read_capabilities(const char *root, const gp_device *device, gp_capabilities *out)
{
    char relative[GP_SYSFS_SIZE], expected[PATH_MAX], parent[PATH_MAX], canonical[PATH_MAX];
    gp_capabilities caps = {.capacity=-1,.charge=GP_CHARGE_UNKNOWN,.feedback={GP_RUMBLE_UNKNOWN,-1}};
    if (!root || !out || !parent_path(device, relative, sizeof(relative)))
        return GP_SNAPSHOT_UNSUPPORTED;
    if (!realpath(root, canonical) ||
        snprintf(expected, sizeof(expected), "%s%s", canonical, relative) >= (int)sizeof(expected) ||
        !realpath(expected, parent) || strcmp(expected, parent))
        return GP_SNAPSHOT_GONE;
    if (!scan(canonical, parent, "power_supply", &caps) ||
        !scan(canonical, parent, "leds", &caps))
        return GP_SNAPSHOT_IO;
    if (!realpath(expected, canonical) || strcmp(canonical, parent))
        return GP_SNAPSHOT_GONE;
    if(caps.leds>=4){
        (void)gp_read_ds3_leds(root,device,&caps.player_leds);
        (void)gp_read_ds4_lightbar(root,device,&caps.lightbar);
    }
    if(caps.leds)(void)gp_read_dualsense_leds(root,device,&caps.dualsense_leds);
    (void)read_playstation_versions(root,device,&caps.playstation_versions);
    (void)gp_read_auxiliary(root,device,&caps.auxiliary);
    *out = caps;
    return GP_SNAPSHOT_OK;
}

bool gp_capabilities_json(FILE *out, const gp_capabilities *caps)
{
    const char *names[] = {"unknown", "charging", "discharging", "full", "not-charging"};
    const char *rumble[] = {"unknown", "not-reported", "advertised"};
    if (!out || !caps || caps->capacity < -1 || caps->capacity > 100 ||
        (unsigned)caps->charge >= sizeof(names) / sizeof(names[0]) || caps->leds > 256 ||
        (unsigned)caps->feedback.rumble >= sizeof(rumble) / sizeof(rumble[0]) ||
        caps->feedback.effects < -1 ||
        (caps->feedback.rumble == GP_RUMBLE_UNKNOWN && caps->feedback.effects != -1) ||
        (caps->player_leds.mapped&&(caps->leds<4||caps->player_leds.mask>15))||
        (caps->lightbar.mapped&&(caps->leds<4||caps->player_leds.mapped))||
        ((caps->dualsense_leds.rgb_mapped||caps->dualsense_leds.players_mapped)&&
         (caps->player_leds.mapped||caps->lightbar.mapped||caps->leds<(unsigned)(caps->dualsense_leds.rgb_mapped+5*caps->dualsense_leds.players_mapped)||caps->dualsense_leds.player_mask>31)))
        return false;
    fprintf(out, "{\"returnValue\":true,\"batteryPresent\":%s,\"capacity\":",
        caps->battery_present ? "true" : "false");
    if (caps->capacity < 0) fputs("null", out); else fprintf(out, "%d", caps->capacity);
    fprintf(out, ",\"charge\":\"%s\",\"ledCount\":%u,\"rumble\":\"%s\",\"effectSlots\":",
            names[caps->charge], caps->leds, rumble[caps->feedback.rumble]);
    if (caps->feedback.effects < 0) fputs("null", out); else fprintf(out, "%d", caps->feedback.effects);
    if(caps->player_leds.mapped)fprintf(out,",\"playerLedMask\":%u",(unsigned)caps->player_leds.mask);
    if(caps->lightbar.mapped)fprintf(out,",\"lightbar\":{\"red\":%u,\"green\":%u,\"blue\":%u,\"enabled\":%s}",
        (unsigned)caps->lightbar.red,(unsigned)caps->lightbar.green,(unsigned)caps->lightbar.blue,caps->lightbar.enabled?"true":"false");
    if(caps->dualsense_leds.rgb_mapped||caps->dualsense_leds.players_mapped){
        const gp_dualsense_leds *d=&caps->dualsense_leds;
        fputs(",\"dualsenseLeds\":{",out);
        if(d->rgb_mapped)fprintf(out,"\"lightbar\":{\"red\":%u,\"green\":%u,\"blue\":%u,\"brightness\":%u}",
            (unsigned)d->red,(unsigned)d->green,(unsigned)d->blue,(unsigned)d->brightness);
        if(d->players_mapped)fprintf(out,"%s\"playerMask\":%u",d->rgb_mapped?",":"",(unsigned)d->player_mask);
        fputs("}",out);
    }
    if(caps->playstation_versions.firmware_known||caps->playstation_versions.hardware_known){
        const gp_playstation_versions *v=&caps->playstation_versions;
        fputs(",\"playstationVersions\":{",out);
        if(v->firmware_known)fprintf(out,"\"firmware\":\"0x%08" PRIx32 "\"",v->firmware);
        if(v->hardware_known)fprintf(out,"%s\"hardware\":\"0x%08" PRIx32 "\"",v->firmware_known?",":"",v->hardware);
        fputs("}",out);
    }
    if(caps->auxiliary.accelerometer||caps->auxiliary.gyroscope||caps->auxiliary.touchpad){
        const gp_auxiliary_capabilities *a=&caps->auxiliary;
        bool comma=false;
        fputs(",\"auxiliary\":{",out);
        if(a->accelerometer){fputs("\"accelerometer\":true",out);comma=true;}
        if(a->gyroscope){fprintf(out,"%s\"gyroscope\":true",comma?",":"");comma=true;}
        if(a->touchpad)fprintf(out,"%s\"touchpad\":\"%s\"",comma?",":"",a->integrated_touchpad?"integrated":"separate");
        fputs("}",out);
    }
    fputs(",\"writeEnabled\":false}\n", out);
    return !ferror(out);
}

/* Identify the exact legacy Sony HID parent, not a model name or an
 * arbitrary LED class symlink. Both DS3 and DS4 mappings use this guard. */
static gp_snapshot_result sony_parent(const char *root,const gp_device *device,const char *driver,
    char canonical[PATH_MAX],char parent[PATH_MAX],char base[32])
{
    char relative[GP_SYSFS_SIZE],path[PATH_MAX],resolved[PATH_MAX],expected[PATH_MAX],prefix[32];
    const char *name;size_t len;unsigned i;
    if(!root||!device||device->vendor!=0x054c||!parent_path(device,relative,sizeof relative))return GP_SNAPSHOT_UNSUPPORTED;
    name=strrchr(relative,'/');if(!name)return GP_SNAPSHOT_UNSUPPORTED;++name;
    if(snprintf(prefix,sizeof prefix,"%04X:%04X:%04X.",(unsigned)device->bus,(unsigned)device->vendor,(unsigned)device->product)>=(int)sizeof prefix)
        return GP_SNAPSHOT_INVALID;
    len=strlen(prefix);
    if(strncmp(name,prefix,len)||strlen(name)!=len+4||strlen(name)>=32)return GP_SNAPSHOT_UNSUPPORTED;
    for(i=0;i<4;i++)if(!strchr("0123456789ABCDEF",name[len+i]))return GP_SNAPSHOT_UNSUPPORTED;
    if(!realpath(root,canonical)||
       snprintf(parent,PATH_MAX,"%s%s",canonical,relative)>=PATH_MAX||
       !realpath(parent,resolved)||strcmp(parent,resolved))return GP_SNAPSHOT_GONE;
    if(snprintf(path,sizeof path,"%s/driver",parent)>=(int)sizeof path||
       snprintf(expected,sizeof expected,"%s/bus/hid/drivers/%s",canonical,driver)>=(int)sizeof expected||
       !realpath(path,resolved)||strcmp(expected,resolved))return GP_SNAPSHOT_UNSUPPORTED;
    memcpy(base,name,strlen(name)+1);return GP_SNAPSHOT_OK;
}
static bool sony_led_path(const char *root,const char *parent,const char *name,char resolved[PATH_MAX])
{
    char path[PATH_MAX],expected[PATH_MAX];
    return snprintf(expected,sizeof expected,"%s/leds/%s",parent,name)<(int)sizeof expected&&
       snprintf(path,sizeof path,"%s/class/leds/%s",root,name)<(int)sizeof path&&
       realpath(path,resolved)&&!strcmp(expected,resolved)&&owned_child(resolved,parent,"leds");
}
static bool sony_channel(const char *root,const char *parent,const char *name,int max,int *value)
{
    char resolved[PATH_MAX],buf[64];
    if(!sony_led_path(root,parent,name,resolved)||!attribute(resolved,"max_brightness",buf,sizeof buf)||number(buf,max)!=max||
       !attribute(resolved,"brightness",buf,sizeof buf))return false;
    *value=number(buf,max);return *value>=0;
}
static bool parent_unchanged(const char *parent)
{
    char resolved[PATH_MAX];
    return realpath(parent,resolved)&&!strcmp(parent,resolved);
}
gp_snapshot_result gp_read_ds3_leds(const char *root,const gp_device *device,gp_ds3_leds *out)
{
    char canonical[PATH_MAX],parent[PATH_MAX],base[32],name[64];
    gp_snapshot_result rc;unsigned i;uint8_t mask=0;
    if(!out)return GP_SNAPSHOT_INVALID;
    *out=(gp_ds3_leds){0,false};
    if(!device||device->product!=0x0268)return GP_SNAPSHOT_UNSUPPORTED;
    rc=sony_parent(root,device,"sony",canonical,parent,base);if(rc!=GP_SNAPSHOT_OK)return rc;
    for(i=0;i<4;i++){
        int value;
        if(snprintf(name,sizeof name,"%s::sony%u",base,i+1)>=(int)sizeof name||
           !sony_channel(canonical,parent,name,1,&value))return GP_SNAPSHOT_UNSUPPORTED;
        if(value)mask|=(uint8_t)(1u<<i);
    }
    if(!parent_unchanged(parent))return GP_SNAPSHOT_GONE;
    out->mask=mask;out->mapped=true;return GP_SNAPSHOT_OK;
}
gp_snapshot_result gp_read_ds4_lightbar(const char *root,const gp_device *device,gp_ds4_lightbar *out)
{
    const char *channels[]={"red","green","blue","global"};
    char canonical[PATH_MAX],parent[PATH_MAX],base[32],name[64];
    gp_snapshot_result rc;unsigned i;int values[4];
    if(!out)return GP_SNAPSHOT_INVALID;
    *out=(gp_ds4_lightbar){0};
    if(!device||(device->product!=0x05c4&&device->product!=0x09cc))return GP_SNAPSHOT_UNSUPPORTED;
    rc=sony_parent(root,device,"sony",canonical,parent,base);if(rc!=GP_SNAPSHOT_OK)return rc;
    for(i=0;i<4;i++){
        if(snprintf(name,sizeof name,"%s:%s",base,channels[i])>=(int)sizeof name||
           !sony_channel(canonical,parent,name,i<3?255:1,&values[i]))return GP_SNAPSHOT_UNSUPPORTED;
    }
    if(!parent_unchanged(parent))return GP_SNAPSHOT_GONE;
    *out=(gp_ds4_lightbar){(uint8_t)values[0],(uint8_t)values[1],(uint8_t)values[2],values[3]!=0,true};
    return GP_SNAPSHOT_OK;
}

static bool rgb_values(char *indices,char *intensities,uint8_t rgb[3])
{
    const char *names[]={"red","green","blue"};
    char *index_save=NULL,*value_save=NULL,*index,*value;
    unsigned i,j,seen=0;
    for(i=0;i<3;i++){
        int n;
        index=strtok_r(i?NULL:indices," \t",&index_save);
        value=strtok_r(i?NULL:intensities," \t",&value_save);
        if(!index||!value||(n=number(value,255))<0)return false;
        for(j=0;j<3;j++)if(!strcmp(index,names[j]))break;
        if(j==3||(seen&(1u<<j)))return false;
        rgb[j]=(uint8_t)n;seen|=1u<<j;
    }
    return !strtok_r(NULL," \t",&index_save)&&!strtok_r(NULL," \t",&value_save);
}
static bool same_directory(const char *path,const struct stat *before)
{
    struct stat after;char resolved[PATH_MAX];
    return realpath(path,resolved)&&!strcmp(path,resolved)&&!lstat(path,&after)&&S_ISDIR(after.st_mode)&&
        before->st_dev==after.st_dev&&before->st_ino==after.st_ino;
}
gp_snapshot_result gp_read_dualsense_leds(const char *root,const gp_device *device,gp_dualsense_leds *out)
{
    char canonical[PATH_MAX],parent[PATH_MAX],base[32],input[PATH_MAX],resolved[PATH_MAX];
    char name[64],indices[64],values[64],buf[64];
    const char *input_name;struct stat parent_before,input_before;
    gp_dualsense_leds result={0};gp_snapshot_result rc;uint8_t rgb[3];
    int brightness,value;unsigned i,mask=0;
    if(!out)return GP_SNAPSHOT_INVALID;
    *out=result;
    if(!device||(device->product!=0x0ce6&&device->product!=0x0df2))return GP_SNAPSHOT_UNSUPPORTED;
    rc=sony_parent(root,device,"playstation",canonical,parent,base);if(rc!=GP_SNAPSHOT_OK)return rc;
    input_name=strrchr(device->sysfs,'/');if(!input_name)return GP_SNAPSHOT_UNSUPPORTED;++input_name;
    if(snprintf(input,sizeof input,"%s%s",canonical,device->sysfs)>=(int)sizeof input||
       lstat(parent,&parent_before)||!S_ISDIR(parent_before.st_mode)||
       lstat(input,&input_before)||!S_ISDIR(input_before.st_mode)||
       !same_directory(input,&input_before))return GP_SNAPSHOT_GONE;
    if(snprintf(name,sizeof name,"%s:rgb:indicator",input_name)<(int)sizeof name&&
       sony_led_path(canonical,parent,name,resolved)&&
       attribute(resolved,"max_brightness",buf,sizeof buf)&&number(buf,255)==255&&
       attribute(resolved,"brightness",buf,sizeof buf)&&(brightness=number(buf,255))>=0&&
       attribute(resolved,"multi_index",indices,sizeof indices)&&
       attribute(resolved,"multi_intensity",values,sizeof values)&&rgb_values(indices,values,rgb)){
        result.red=rgb[0];result.green=rgb[1];result.blue=rgb[2];result.brightness=(uint8_t)brightness;
        result.rgb_mapped=true;
    }
    for(i=0;i<5;i++){
        if(snprintf(name,sizeof name,"%s:white:player-%u",input_name,i+1)>=(int)sizeof name||
           !sony_channel(canonical,parent,name,1,&value))break;
        if(value)mask|=1u<<i;
    }
    if(i==5){result.players_mapped=true;result.player_mask=(uint8_t)mask;}
    if(!same_directory(parent,&parent_before)||!same_directory(input,&input_before)||
       sony_parent(root,device,"playstation",canonical,parent,base)!=GP_SNAPSHOT_OK)return GP_SNAPSHOT_GONE;
    if(!result.rgb_mapped&&!result.players_mapped)return GP_SNAPSHOT_UNSUPPORTED;
    *out=result;return GP_SNAPSHOT_OK;
}

/* hid-playstation exposes these cached u32 attributes using 0x%08x.
 * No feature reports, firmware updates or raw HID reads are involved. */
static bool version_attribute(const char *parent,const char *name,uint32_t *value)
{
    char buf[64];uint32_t n=0;size_t i;
    if(!attribute(parent,name,buf,sizeof(buf))||strlen(buf)!=10||strncmp(buf,"0x",2))return false;
    for(i=2;i<10;i++){
        unsigned digit;
        if(buf[i]>='0'&&buf[i]<='9')digit=(unsigned)(buf[i]-'0');
        else if(buf[i]>='a'&&buf[i]<='f')digit=(unsigned)(buf[i]-'a'+10);
        else return false;
        n=(n<<4)|digit;
    }
    *value=n;return true;
}
static gp_snapshot_result read_playstation_versions(const char *root,const gp_device *device,gp_playstation_versions *out)
{
    char canonical[PATH_MAX],parent[PATH_MAX],base[32],input[PATH_MAX];
    struct stat parent_before,input_before;
    gp_playstation_versions result={0};gp_snapshot_result rc;
    *out=result;
    if(!device||(device->product!=0x05c4&&device->product!=0x09cc&&device->product!=0x0ce6&&device->product!=0x0df2))return GP_SNAPSHOT_UNSUPPORTED;
    rc=sony_parent(root,device,"playstation",canonical,parent,base);if(rc!=GP_SNAPSHOT_OK)return rc;
    if(snprintf(input,sizeof input,"%s%s",canonical,device->sysfs)>=(int)sizeof input||
       lstat(parent,&parent_before)||!S_ISDIR(parent_before.st_mode)||
       lstat(input,&input_before)||!S_ISDIR(input_before.st_mode)||!same_directory(input,&input_before))return GP_SNAPSHOT_GONE;
    result.firmware_known=version_attribute(parent,"firmware_version",&result.firmware);
    result.hardware_known=version_attribute(parent,"hardware_version",&result.hardware);
    if(!same_directory(parent,&parent_before)||!same_directory(input,&input_before)||
       sony_parent(root,device,"playstation",canonical,parent,base)!=GP_SNAPSHOT_OK)return GP_SNAPSHOT_GONE;
    if(!result.firmware_known&&!result.hardware_known)return GP_SNAPSHOT_UNSUPPORTED;
    *out=result;return GP_SNAPSHOT_OK;
}

/* Input sysfs bitmaps are emitted in descending kernel unsigned-long
 * words, not as one arbitrary hexadecimal integer. Target webOS and
 * its kernel are both 32-bit; native host fixtures use their own width.
 * All auxiliary axes/properties of interest fit in 64 bits. */
static bool bitmap64(const char *text,unsigned bits,uint64_t *out)
{
    uint64_t value=0,word=0;
    unsigned digits=0,words=0;
    const char *p;
    if(bits!=32&&bits!=64)return false;
    for(p=text;;p++){
        unsigned digit;
        if(*p==' '||!*p){
            if(!digits||++words>64/bits)return false;
            if(bits==64)value=word;
            else value=(value<<32)|word;
            if(!*p)break;
            digits=0;word=0;continue;
        }
        if(*p>='0'&&*p<='9')digit=(unsigned)(*p-'0');
        else if(*p>='a'&&*p<='f')digit=(unsigned)(*p-'a'+10);
        else return false;
        if(++digits>bits/4)return false;
        word=(word<<4)|digit;
    }
    *out=value;return true;
}
static bool input_bitmap(const char *dir,const char *name,uint64_t *out)
{
    char buf[64];
    return attribute(dir,name,buf,sizeof buf)&&bitmap64(buf,sizeof(unsigned long)*CHAR_BIT,out);
}
static bool input_ids(const char *dir,const gp_device *d)
{
    const char *fields[]={"id/bustype","id/vendor","id/product","id/version"};
    unsigned expected[]={d->bus,d->vendor,d->product,d->version},i;
    char buf[32],want[5];
    for(i=0;i<4;i++){
        snprintf(want,sizeof want,"%04x",expected[i]);
        if(!attribute(dir,fields[i],buf,sizeof buf)||strcmp(buf,want))return false;
    }
    return true;
}
#define GP_ABS_TOUCH_MASK ((UINT64_C(1)<<47)|(UINT64_C(1)<<53)|(UINT64_C(1)<<54)|(UINT64_C(1)<<57))
static bool input_dir_name(const char *name)
{
    const char *p;
    if(strncmp(name,"input",5)||!name[5])return false;
    for(p=name+5;*p;p++)if(*p<'0'||*p>'9')return false;
    return true;
}
/* Resolve exactly one event child of the verified auxiliary input
 * directory. Never accept a class alias into a different HID parent. */
static bool aux_event_name(const char *s)
{
    const char *p;
    if(strncmp(s,"event",5)||!s[5]||strlen(s)>=GP_HANDLER_SIZE)return false;
    for(p=s+5;*p;p++)if(*p<'0'||*p>'9')return false;
    return true;
}
static bool auxiliary_selection(const char *root,const char *child,const gp_device *primary,const char *name,gp_device *out)
{
    gp_device d={0};DIR *entries;struct dirent *entry;struct stat before,event;
    char path[PATH_MAX],resolved[PATH_MAX],expected[PATH_MAX];
    unsigned count=0,scanned=0;bool ok=true;
    if(strlen(name)>=sizeof d.name||strlen(child+strlen(root))>=sizeof d.sysfs||
       lstat(child,&before)||!same_directory(child,&before))return false;
    d.bus=primary->bus;d.vendor=primary->vendor;d.product=primary->product;d.version=primary->version;
    strcpy(d.name,name);strcpy(d.sysfs,child+strlen(root));
    if(!read_attribute(child,"uniq",d.unique,sizeof d.unique,true)||strcmp(d.unique,primary->unique)||
       !read_attribute(child,"phys",d.physical,sizeof d.physical,true))return false;
    entries=opendir(child);if(!entries)return false;
    for(;;){
        errno=0;entry=readdir(entries);
        if(!entry){if(errno)ok=false;break;}
        if(++scanned>64){ok=false;break;}
        if(!aux_event_name(entry->d_name))continue;
        if(++count!=1){ok=false;break;}
        if(snprintf(expected,sizeof expected,"%s/%s",child,entry->d_name)>=(int)sizeof expected||
           lstat(expected,&event)||!same_directory(expected,&event)||
           snprintf(path,sizeof path,"%s/class/input/%s",root,entry->d_name)>=(int)sizeof path||
           !realpath(path,resolved)||strcmp(resolved,expected)||
           snprintf(path,sizeof path,"%s/class/input/%s/device",root,entry->d_name)>=(int)sizeof path||
           !realpath(path,resolved)||strcmp(resolved,child)){ok=false;break;}
        strcpy(d.event,entry->d_name);
    }
    closedir(entries);
    if(!ok||count!=1||!strcmp(d.event,primary->event)||!same_directory(child,&before))return false;
    *out=d;return true;
}
gp_snapshot_result gp_find_auxiliary(const char *root,const gp_device *d,gp_auxiliary_capabilities *out,gp_auxiliary_selection *selected)
{
    char canonical[PATH_MAX],parent[PATH_MAX],base[32],input[PATH_MAX],dir[PATH_MAX],child[PATH_MAX];
    char name[GP_NAME_SIZE+32],motion[GP_NAME_SIZE+32],touch[GP_NAME_SIZE+32];
    struct stat p_before,i_before,dir_before,c_before;
    gp_auxiliary_capabilities result={0};gp_auxiliary_selection selection={0};
    gp_snapshot_result rc;
    DIR *entries=NULL;struct dirent *entry;
    unsigned scanned=0,motion_count=0,touch_count=0;
    bool legacy=false,ok=true;
    uint64_t axes,props;
    if(!out)return GP_SNAPSHOT_INVALID;
    *out=result;if(selected)*selected=selection;
    if(!d||!memchr(d->unique,0,sizeof d->unique)||!memchr(d->name,0,sizeof d->name)||!d->name[0]||
       (d->product!=0x05c4&&d->product!=0x09cc&&d->product!=0x0ce6&&d->product!=0x0df2))return GP_SNAPSHOT_UNSUPPORTED;
    rc=sony_parent(root,d,"playstation",canonical,parent,base);
    if(rc==GP_SNAPSHOT_UNSUPPORTED&&(d->product==0x05c4||d->product==0x09cc)){
        rc=sony_parent(root,d,"sony",canonical,parent,base);legacy=true;
    }
    if(rc!=GP_SNAPSHOT_OK)return rc;
    if(snprintf(input,sizeof input,"%s%s",canonical,d->sysfs)>=(int)sizeof input||
       lstat(parent,&p_before)||!S_ISDIR(p_before.st_mode)||
       lstat(input,&i_before)||!S_ISDIR(i_before.st_mode)||!same_directory(input,&i_before)||
       !input_ids(input,d)||!attribute(input,"name",name,sizeof name)||strcmp(name,d->name))return GP_SNAPSHOT_GONE;
    if(legacy){
        /* Linux 4.4 hid-sony registers MT slots on the primary input.
         * Do not interpret undocumented DS3/DS4 motion/pressure axes. */
        if(input_bitmap(input,"capabilities/abs",&axes)&&(axes&GP_ABS_TOUCH_MASK)==GP_ABS_TOUCH_MASK)
            result.touchpad=result.integrated_touchpad=true;
    }else{
        snprintf(motion,sizeof motion,"%s Motion Sensors",d->name);
        snprintf(touch,sizeof touch,"%s Touchpad",d->name);
        if(snprintf(dir,sizeof dir,"%s/input",parent)>=(int)sizeof dir||
           lstat(dir,&dir_before)||!S_ISDIR(dir_before.st_mode)||!same_directory(dir,&dir_before))return GP_SNAPSHOT_GONE;
        entries=opendir(dir);if(!entries)return GP_SNAPSHOT_IO;
        for(;;){
            errno=0;entry=readdir(entries);
            if(!entry){if(errno)ok=false;break;}
            if(++scanned>64){ok=false;break;}
            if(!input_dir_name(entry->d_name))continue;
            if(snprintf(child,sizeof child,"%s/%s",dir,entry->d_name)>=(int)sizeof child||
               !strcmp(child,input)||lstat(child,&c_before)||!S_ISDIR(c_before.st_mode)||
               !same_directory(child,&c_before)||!input_ids(child,d)||
               !attribute(child,"name",name,sizeof name))continue;
            if(strcmp(name,motion)&&strcmp(name,touch))continue;
            if(!strcmp(name,motion)){
                ++motion_count;
                if(input_bitmap(child,"properties",&props)&&(props&(UINT64_C(1)<<6))&&
                   input_bitmap(child,"capabilities/abs",&axes)&&same_directory(child,&c_before)){
                    result.accelerometer=(axes&7)==7;
                    result.gyroscope=(axes&56)==56;
                    if(selected&&(result.accelerometer||result.gyroscope))selection.motion_found=auxiliary_selection(canonical,child,d,name,&selection.motion);
                }
            }else{
                ++touch_count;
                if(input_bitmap(child,"properties",&props)&&(props&(UINT64_C(1)<<2))&&
                   input_bitmap(child,"capabilities/abs",&axes)&&
                   (axes&GP_ABS_TOUCH_MASK)==GP_ABS_TOUCH_MASK&&same_directory(child,&c_before)){
                    result.touchpad=true;
                    if(selected)selection.touch_found=auxiliary_selection(canonical,child,d,name,&selection.touch);
                }
            }
        }
        closedir(entries);
        if(!ok||!same_directory(dir,&dir_before))return GP_SNAPSHOT_IO;
        if(motion_count!=1){result.accelerometer=result.gyroscope=false;selection.motion_found=false;}
        if(touch_count!=1){result.touchpad=false;selection.touch_found=false;}
    }
    if(!same_directory(parent,&p_before)||!same_directory(input,&i_before)||
       sony_parent(root,d,legacy?"sony":"playstation",canonical,parent,base)!=GP_SNAPSHOT_OK)return GP_SNAPSHOT_GONE;
    if(!result.accelerometer&&!result.gyroscope&&!result.touchpad)return GP_SNAPSHOT_UNSUPPORTED;
    *out=result;if(selected)*selected=selection;return GP_SNAPSHOT_OK;
}

gp_snapshot_result gp_read_auxiliary(const char *root,const gp_device *d,gp_auxiliary_capabilities *out)
{return gp_find_auxiliary(root,d,out,NULL);}
