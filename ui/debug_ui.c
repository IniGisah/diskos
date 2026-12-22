/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "screens.h"
#include "theme.h"
#include "theme_kit.h"
#include "config.h"
#include "fwcaps.h"
#include "ipc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <crypt.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PWFILE "/usr/data/sshd/current_pw"   /* persisted plaintext (0600) so the screen survives an mq_ui restart */

/* Debug Mode: enable/disable diskOS remote debug access from the UI.
 *   - SSH (dropbear over WiFi) with a RANDOM per-enable password shown ONLY here (never the stock
 *     password, never anything shipped in the repo). We hash it with crypt() and hand the hash to
 *     /usr/project/diskos-debug.sh, which overlays a private shadow over /etc/shadow.
 *   - a USB serial root shell on /dev/ttyGS0 (local-USB only).
 * State is intentionally NOT persisted across reboots: debug access comes back OFF after a restart. */

#define DBG "/usr/project/diskos-debug.sh"
#define ADB_GADGET_DIR "/sys/kernel/config/usb_gadget/adb_demo"
#define ADB_UDC_PATH   "/sys/kernel/config/usb_gadget/adb_demo/UDC"

static lv_obj_t *g_ssh, *g_pw, *g_serial, *g_warn, *g_btn, *g_btnlbl, *g_adb_btn, *g_adb_btnlbl;
static int  g_on = 0;
static char g_pwtext[16] = "";
static int  g_adb_pending = 0; /* 0 idle, 1 enabling, 2 disabling */
static int  g_adb_ticks = 0;
static int  g_adb_failed = 0;
static lv_timer_t *g_adb_timer = NULL;

extern int ui_run_bounded(char *const argv[], int timeout_ms);   /* main.c: bounded fork+exec */
extern int ui_sd_is_held(void);
extern int ui_source_switch_pending(void);

static int adb_udc_bound(void){
    FILE *f = fopen(ADB_UDC_PATH, "r");
    if(!f) return 0;
    char b[64] = {0};
    size_t n = fread(b, 1, sizeof b - 1, f);
    int rerr = ferror(f);
    fclose(f);
    if(rerr) return 0;
    for(size_t i = 0; i < n; i++) if(b[i] > ' ') return 1;
    return 0;
}

static int adb_gadget_present(void){
    return access(ADB_GADGET_DIR, F_OK) == 0;
}

int debug_adb_active(void){
    if(!fw_has_adb()) return 0;
    return g_adb_pending == 1 || adb_udc_bound() || adb_gadget_present();
}

/* Mirror V2.73 mq_player's adb_stop() (0x48a764) without unmounting /sys/kernel/config.
 * Needed when an orphaned adb_demo directory survives a restart: mq_player's RAM-only
 * prev_usb_mode starts at 0, so 0642000C0000 is treated as a no-op and never runs adb_stop(). */
static void adb_cleanup_orphan(void){
    if(adb_gadget_present()){
        FILE *f = fopen(ADB_UDC_PATH, "w");
        if(f) fclose(f);
    }
    char *k1[] = { "killall", "adbd", NULL };
    char *k2[] = { "killall", "adbserver.sh", NULL };
    ui_run_bounded(k1, 2000);
    ui_run_bounded(k2, 2000);

    umount2("/dev/usb-ffs/adb", MNT_DETACH);
    umount("/dev/usb-ffs/adb");

    unlink("/sys/kernel/config/usb_gadget/adb_demo/configs/c.1/gser.0");
    unlink("/sys/kernel/config/usb_gadget/adb_demo/configs/c.1/ffs.adb");
    rmdir("/sys/kernel/config/usb_gadget/adb_demo/functions/gser.0");
    rmdir("/sys/kernel/config/usb_gadget/adb_demo/functions/ffs.adb");
    rmdir("/sys/kernel/config/usb_gadget/adb_demo/configs/c.1/strings/0x409");
    rmdir("/sys/kernel/config/usb_gadget/adb_demo/configs/c.1");
    rmdir("/sys/kernel/config/usb_gadget/adb_demo/strings/0x409");
    rmdir("/sys/kernel/config/usb_gadget/adb_demo");

    umount2("/dev/usb-ffs/adb", MNT_DETACH);
    rmdir("/dev/usb-ffs/adb");
    rmdir("/dev/usb-ffs");
}

void debug_adb_teardown_sync(void){
    if(!fw_has_adb() || (!adb_udc_bound() && !adb_gadget_present())) return;
    if(ipc_player_ready()) ipc_send_cmd("0642000C0000");
    for(int i = 0; i < 15; i++){
        if(!adb_udc_bound() && !adb_gadget_present()) return;
        usleep(100000);
    }
    if(adb_udc_bound() || adb_gadget_present()) adb_cleanup_orphan();
}

static int has_diskos_debug_sh(void){
    return access(DBG, X_OK) == 0;
}

static void adb_timer_stop(void){
    if(g_adb_timer){ lv_timer_delete(g_adb_timer); g_adb_timer = NULL; }
}

/* Returns 0 on success, -1 if secure entropy is unavailable. A network-root password must NEVER fall
 * back to a fixed/weak value, so the caller refuses to enable SSH on failure. */
static int rnd_alnum(char *out, int n){
    static const char cs[] = "abcdefghijkmnpqrstuvwxyz23456789";   /* 32 chars, no ambiguous 0/o/1/l */
    unsigned char b[32];
    int fd = open("/dev/urandom", O_RDONLY);
    if(fd < 0) return -1;
    ssize_t got = read(fd, b, sizeof b);
    close(fd);
    if(got != (ssize_t)sizeof b) return -1;
    if(n > (int)sizeof b) n = sizeof b;
    for(int i = 0; i < n; i++) out[i] = cs[b[i] & 31];
    out[n] = 0;
    return 0;
}

static int wlan_ip(char *out, int n){
    int s = socket(AF_INET, SOCK_DGRAM, 0); if(s < 0) return 0;
    struct ifreq ifr; memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, "wlan0", IFNAMSIZ-1);
    int ok = (ioctl(s, SIOCGIFADDR, &ifr) == 0);
    if(ok){ struct sockaddr_in *a = (struct sockaddr_in *)&ifr.ifr_addr;
            snprintf(out, n, "%s", inet_ntoa(a->sin_addr)); }
    close(s);
    return ok;
}

/* Is dropbear actually running? Scan /proc/<pid>/comm - so the screen reflects REAL state (e.g. after
 * an mq_ui restart while SSH kept running), not a stale in-memory flag. */
static int ssh_running(void){
    DIR *d = opendir("/proc"); if(!d) return 0;
    struct dirent *e; int found = 0;
    while((e = readdir(d))){
        if(e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char p[sizeof e->d_name + sizeof "/proc//comm"]; snprintf(p, sizeof p, "/proc/%s/comm", e->d_name);
        FILE *f = fopen(p, "r"); if(!f) continue;
        char c[32] = ""; if(fgets(c, sizeof c, f) && strncmp(c, "dropbearmulti", 13) == 0) found = 1;
        fclose(f);
        if(found) break;
    }
    closedir(d);
    return found;
}

/* Same verification rule as diskos-debug.sh serial_alive(): pidfile PID exists and cmdline has ttyGS0. */
static int serial_running(void){
    FILE *pf = fopen("/usr/data/sshd/serial.pid", "r");
    if(!pf) return 0;
    char spid[32] = "";
    if(!fgets(spid, sizeof spid, pf)){ fclose(pf); return 0; }
    fclose(pf);
    long pid = strtol(spid, NULL, 10);
    if(pid <= 1) return 0;
    char cp[64];
    snprintf(cp, sizeof cp, "/proc/%ld/cmdline", pid);
    FILE *cf = fopen(cp, "r");
    if(!cf) return 0;
    char cmd[256];
    size_t n = fread(cmd, 1, sizeof cmd - 1, cf);
    fclose(cf);
    for(size_t i = 0; i < n; i++) if(cmd[i] == '\0') cmd[i] = ' ';
    cmd[n] = 0;
    return strstr(cmd, "ttyGS0") != NULL;
}

static int dev_serial_capable(void){
    return access("/etc/init.d/S99usbserial", X_OK) == 0;
}

static int usb_mode_active(void){
    int m = ui_get_source_mode();
    return m == 1 || m == 3 || m == 4;
}

void debug_serial_suspend_for_usb(void){
    if(access("/sys/kernel/config/usb_gadget/serial_demo", F_OK) != 0 &&
       access("/tmp/.diskos_serial_enable", F_OK) != 0 &&
       !serial_running()){
        return;
    }
    char *a[] = { DBG, "serial-off", NULL };
    ui_run_bounded(a, 4000);
}

/* Is our private shadow overlay currently bind-mounted over /etc/shadow? SSH is only truly OFF when
 * BOTH dropbear is gone AND this overlay is dropped - otherwise a blocked/killed ssh-off could leave
 * the overlay mounted, and reporting OFF would be a lie (and re-enable logic could misbehave). */
static int overlay_mounted(void){
    /* Fail CLOSED: if we cannot read /proc/mounts we must not claim the overlay is gone (that could
     * let the UI report OFF while stock shadow is still overlaid). Unknown -> treat as still mounted. */
    FILE *f = fopen("/proc/mounts", "r"); if(!f) return 1;
    char line[512]; int m = 0;
    while(fgets(line, sizeof line, f)){ if(strstr(line, " /etc/shadow ")){ m = 1; break; } }
    fclose(f);
    return m;
}

static void pw_load(void){
    g_pwtext[0] = 0;
    FILE *f = fopen(PWFILE, "r");
    if(f){ if(fgets(g_pwtext, sizeof g_pwtext, f)){ char *nl = strchr(g_pwtext, '\n'); if(nl) *nl = 0; } fclose(f); }
}
static void pw_store(void){
    FILE *f = fopen(PWFILE, "w");
    if(f){ fchmod(fileno(f), 0600); fprintf(f, "%s\n", g_pwtext); fclose(f); }
}

static void layout_buttons(void){
    int adb_cap = fw_has_adb();
    int dbg_sh = has_diskos_debug_sh();
    if(!g_btn || !g_adb_btn) return;
    if(adb_cap && !dbg_sh){
        lv_obj_add_flag(g_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_adb_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_size(g_adb_btn, 190, 50);
        lv_obj_align(g_adb_btn, LV_ALIGN_BOTTOM_MID, 0, -46);
    } else if(adb_cap && dbg_sh){
        lv_obj_remove_flag(g_adb_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_size(g_adb_btn, 144, 48);
        lv_obj_set_size(g_btn, 144, 48);
        lv_obj_align(g_adb_btn, LV_ALIGN_BOTTOM_MID, -78, -46);
        lv_obj_align(g_btn, LV_ALIGN_BOTTOM_MID, 78, -46);
    } else {
        lv_obj_add_flag(g_adb_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_size(g_btn, 190, 50);
        lv_obj_align(g_btn, LV_ALIGN_BOTTOM_MID, 0, -46);
    }
}

static void refresh(void){
    char b[96];
    int adb_cap = fw_has_adb();
    int dbg_sh = has_diskos_debug_sh();
    int adb_on = adb_cap ? adb_udc_bound() : 0;
    int adb_dir = adb_cap ? adb_gadget_present() : 0;
    layout_buttons();

    if(adb_cap && !dbg_sh){
        /* Mode 1: App Edition / stock V2.73 without diskos-debug.sh -> ADB-only view */
        if(g_adb_pending == 1){
            lv_label_set_text(g_ssh, "Starting ADB...");
            lv_label_set_text(g_adb_btnlbl, "Disable ADB");
            lv_label_set_text(g_serial, "Waiting for USB-C ADB gadget");
        } else if(g_adb_pending == 2){
            lv_label_set_text(g_ssh, "Stopping ADB...");
            lv_label_set_text(g_adb_btnlbl, "Enable ADB");
            lv_label_set_text(g_serial, "Tearing down USB-C ADB gadget");
        } else if(adb_on){
            lv_label_set_text(g_ssh, "ADB Debugging: ON");
            lv_label_set_text(g_adb_btnlbl, "Disable ADB");
            lv_label_set_text(g_serial, "Connect USB-C for adb shell / adb push");
        } else if(g_adb_failed || adb_dir){
            lv_label_set_text(g_ssh, "ADB Failed (adbd not running)");
            lv_label_set_text(g_adb_btnlbl, "Disable ADB");
            lv_label_set_text(g_serial, "Tap Disable ADB to reset, then retry");
        } else {
            lv_label_set_text(g_ssh, "ADB Debugging: OFF");
            lv_label_set_text(g_adb_btnlbl, "Enable ADB");
            lv_label_set_text(g_serial, "Connect USB-C for adb shell / adb push");
        }
        lv_obj_add_flag(g_pw, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_serial, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(g_warn, "Root access over USB-C. Turn OFF when finished.");
        return;
    }

    if(g_on){
        char ip[40] = "";
        if(wlan_ip(ip, sizeof ip)) snprintf(b, sizeof b, "ssh root@%s", ip);
        else                       snprintf(b, sizeof b, "SSH: connect to WiFi first");
        lv_label_set_text(g_ssh, b);
        snprintf(b, sizeof b, "Password:  %s", g_pwtext);       lv_label_set_text(g_pw, b);
        if(adb_cap){
            if(g_adb_pending == 1)      lv_label_set_text(g_serial, "ADB: starting...");
            else if(g_adb_pending == 2) lv_label_set_text(g_serial, "ADB: stopping...");
            else if(adb_on)             lv_label_set_text(g_serial, "ADB: ON (USB-C)");
            else if(g_adb_failed || adb_dir) lv_label_set_text(g_serial, "ADB: failed (adbd not running)");
            else                        lv_label_set_text(g_serial, "ADB: OFF");
        } else if(access("/dev/ttyGS0", F_OK) == 0 && serial_running()){
            lv_label_set_text(g_serial, "Serial: USB-C (/dev/ttyACM0)");
        } else if(dev_serial_capable() && usb_mode_active()){
            lv_label_set_text(g_serial, "Serial: paused (USB mode active)");
        } else if(dev_serial_capable()){
            lv_label_set_text(g_serial, "Serial: inactive");
        } else {
            lv_label_set_text(g_serial, "Serial: not available (SSH only)");
        }
        lv_label_set_text(g_warn, "This gives ROOT access to the device. Turn it OFF when finished.");
        lv_label_set_text(g_btnlbl, adb_cap ? "Disable SSH" : "Disable Debug");
        lv_obj_remove_flag(g_pw, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_serial, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_label_set_text(g_ssh, adb_cap ? "SSH is OFF" : "Debug access is OFF");
        lv_obj_add_flag(g_pw, LV_OBJ_FLAG_HIDDEN);
        if(adb_cap){
            if(g_adb_pending == 1)      lv_label_set_text(g_serial, "ADB: starting...");
            else if(g_adb_pending == 2) lv_label_set_text(g_serial, "ADB: stopping...");
            else if(adb_on)             lv_label_set_text(g_serial, "ADB: ON (USB-C)");
            else if(g_adb_failed || adb_dir) lv_label_set_text(g_serial, "ADB: failed (adbd not running)");
            else                        lv_label_set_text(g_serial, "ADB: OFF");
            lv_obj_remove_flag(g_serial, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(g_warn, "Enables root ADB over USB-C or SSH over Wi-Fi.");
            lv_label_set_text(g_btnlbl, "Enable SSH");
        } else {
            lv_obj_add_flag(g_serial, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(g_warn, dev_serial_capable()
                ? "Enables SSH over Wi-Fi and USB-C serial console."
                : "Enables SSH over Wi-Fi with a fresh random password.");
            lv_label_set_text(g_btnlbl, "Enable Debug");
        }
    }
    if(adb_cap){
        lv_label_set_text(g_adb_btnlbl,
            (adb_on || adb_dir || g_adb_pending == 1) ? "Disable ADB" : "Enable ADB");
    }
}

static void adb_poll_cb(lv_timer_t *t){
    (void)t;
    if(screen_current() != SCR_DEBUG){
        adb_timer_stop();
        return;
    }
    int bound = adb_udc_bound();
    int present = adb_gadget_present();
    if(g_adb_pending == 1 && bound){
        g_adb_pending = 0;
        g_adb_failed = 0;
        adb_timer_stop();
        refresh();
    } else if(g_adb_pending == 2 && !bound && !present){
        g_adb_pending = 0;
        g_adb_failed = 0;
        adb_timer_stop();
        refresh();
    } else if(++g_adb_ticks >= 30){
        if(g_adb_pending == 1 && !bound) g_adb_failed = 1;
        else if(g_adb_pending == 2 && (bound || present)) g_adb_failed = 1;
        g_adb_pending = 0;
        adb_timer_stop();
        refresh();
    } else if(g_adb_pending == 2 && g_adb_ticks == 4 && present){
        /* mq_player ignored 0642000C0000 (e.g., prev_usb_mode already 0 after restart): tear down orphan gadget */
        adb_cleanup_orphan();
        bound = adb_udc_bound();
        present = adb_gadget_present();
        if(!bound && !present){
            g_adb_pending = 0;
            g_adb_failed = 0;
            adb_timer_stop();
            refresh();
        }
    }
}

static void toggle_adb(void){
    if(adb_udc_bound() || adb_gadget_present() || g_adb_pending == 1){
        if(!ipc_player_ready()){
            lv_label_set_text(g_warn, "Player not ready - try again");
            return;
        }
        if(ipc_send_cmd("0642000C0000") < 0){
            lv_label_set_text(g_warn, "Could not send ADB stop command");
            return;
        }
        g_adb_pending = 2;
        g_adb_ticks = 0;
        g_adb_failed = 0;
        if(!g_adb_timer) g_adb_timer = lv_timer_create(adb_poll_cb, 500, NULL);
        refresh();
    } else {
        if(!ipc_player_ready()){
            lv_label_set_text(g_warn, "Player not ready - try again");
            return;
        }
        if(!ipc_confirmed_snapshot(NULL)){
            lv_label_set_text(g_warn, "Player starting - try again");
            return;
        }
        if(usb_mode_active() || ui_source_switch_pending()){
            lv_label_set_text(g_warn, "Switch to Local mode first");
            return;
        }
        debug_serial_suspend_for_usb();
        if(ipc_send_cmd("0642000C0003") < 0){
            lv_label_set_text(g_warn, "Could not send ADB start command");
            return;
        }
        g_adb_pending = 1;
        g_adb_ticks = 0;
        g_adb_failed = 0;
        if(!g_adb_timer) g_adb_timer = lv_timer_create(adb_poll_cb, 500, NULL);
        refresh();
    }
}

static void adb_btn_cb(lv_event_t *e){ (void)e; toggle_adb(); }

static void root_del_cb(lv_event_t *e){
    if(lv_event_get_code(e) == LV_EVENT_DELETE){
        adb_timer_stop();
        g_ssh = g_pw = g_serial = g_warn = g_btn = g_btnlbl = g_adb_btn = g_adb_btnlbl = NULL;
    }
}

static void enable_dbg(void){
    char pw[16], salt[16], setting[24];
    if(rnd_alnum(pw, 10) != 0 || rnd_alnum(salt, 8) != 0){
        lv_label_set_text(g_warn, "No secure random available - NOT enabled."); return;
    }
    snprintf(setting, sizeof setting, "$6$%s$", salt);
    char *h = crypt(pw, setting);
    if(!h || h[0] != '$'){ lv_label_set_text(g_warn, "Could not hash password - NOT enabled."); return; }
    strncpy(g_pwtext, pw, sizeof g_pwtext - 1); g_pwtext[sizeof g_pwtext - 1] = 0;
    char *a1[] = { DBG, "ssh-on", h, NULL };     ui_run_bounded(a1, 12000);
    if(!usb_mode_active() && !adb_udc_bound() && !adb_gadget_present()){
        char *a2[] = { DBG, "serial-on", NULL };
        ui_run_bounded(a2, 6000);
    }
    int ssh_ok = ssh_running();
    int ov_ok = overlay_mounted();
    int ser_ok = serial_running();
    if(ssh_ok){ pw_store(); g_on = 1; }
    else if(ov_ok || ser_ok){ memset(g_pwtext, 0, sizeof g_pwtext); g_on = 1; }
    else { memset(g_pwtext, 0, sizeof g_pwtext); g_on = 0; }
    refresh();
    if(g_on && !ssh_ok && ov_ok)
        lv_label_set_text(g_warn, "SSH did not start cleanly - press Disable to reset, then try again.");
    else if(!ssh_ok && ser_ok)
        lv_label_set_text(g_warn, "Serial active; SSH unavailable until Wi-Fi is connected.");
    else if(!g_on)
        lv_label_set_text(g_warn, "Could not start SSH - check WiFi and try again.");
}

static void disable_dbg(void){
    /* 12s bound MUST exceed the worst-case ssh-off duration (~6s: kill-wait + settle + umount) so the
     * helper always finishes the umount before we can kill it - otherwise ssh_running() could read
     * false while the shadow overlay is still mounted, and we'd wrongly report OFF. */
    char *a1[] = { DBG, "ssh-off", NULL };     ui_run_bounded(a1, 12000);
    char *a2[] = { DBG, "serial-off", NULL };  ui_run_bounded(a2, 5000);
    /* Verify it actually stopped: report OFF only if dropbear, shadow overlay, and serial are down. */
    if(!ssh_running() && !overlay_mounted() && !serial_running()){ unlink(PWFILE); memset(g_pwtext, 0, sizeof g_pwtext); g_on = 0; }
    else g_on = 1;
    refresh();
    if(g_on) lv_label_set_text(g_warn, "Debug access did not fully stop - still ON. Try Disable again.");
}

static void btn_cb(lv_event_t *e){ (void)e; if(g_on) disable_dbg(); else enable_dbg(); }

/* On open, reflect the REAL state (dropbear or serial running?) + reload the persisted password, so a restart
 * or a re-open never offers "Enable" while debug access is live. */
void debug_open(void){
    if(has_diskos_debug_sh()){
        g_on = ssh_running() || overlay_mounted() || serial_running();
        if(g_on) pw_load(); else g_pwtext[0] = 0;
    } else {
        g_on = 0;
        g_pwtext[0] = 0;
    }
    if(g_adb_pending && !g_adb_timer) g_adb_timer = lv_timer_create(adb_poll_cb, 500, NULL);
    refresh();
    screen_show(SCR_DEBUG);
}

void debug_create(lv_obj_t *root){
    ui_header(root, "Debug Mode");   /* shared header: gives Debug Mode the standard back chevron so it
                                      * isn't a dead-end for users who don't know the edge-swipe gesture */

    /* The ssh command + password are what you read off the screen and type, so they get the HIGHEST
     * contrast (bright white); the password also gets the accent colour + bigger font to stand out. */
    g_ssh = lv_label_create(root);
    lv_obj_set_width(g_ssh, 320); lv_obj_set_style_text_align(g_ssh, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(g_ssh, TC(TEXT_PRIMARY), 0);
    lv_obj_align(g_ssh, LV_ALIGN_TOP_MID, 0, 94);

    g_pw = lv_label_create(root);
    lv_obj_set_width(g_pw, 320); lv_obj_set_style_text_align(g_pw, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(g_pw, TF(UI_24), 0);
    lv_obj_set_style_text_color(g_pw, ui_current_accent(), 0);
    lv_obj_align(g_pw, LV_ALIGN_TOP_MID, 0, 122);

    g_serial = lv_label_create(root);
    lv_obj_set_width(g_serial, 300); lv_obj_set_style_text_align(g_serial, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(g_serial, TC(TEXT_MUTED), 0);
    lv_obj_align(g_serial, LV_ALIGN_TOP_MID, 0, 158);

    g_warn = lv_label_create(root);
    lv_obj_set_width(g_warn, 280); lv_label_set_long_mode(g_warn, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(g_warn, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(g_warn, TC(STATUS_WARNING), 0);
    lv_obj_align(g_warn, LV_ALIGN_TOP_MID, 0, 190);

    g_btn = lv_button_create(root);
    lv_obj_set_size(g_btn, 190, 50);
    lv_obj_set_style_shadow_width(g_btn, 0, 0);   /* no LVGL default-theme drop shadow: every other button is flat */
    lv_obj_align(g_btn, LV_ALIGN_BOTTOM_MID, 0, -46);
    ui_on(g_btn, btn_cb, LV_EVENT_CLICKED, NULL, "debug_ui.btn", UI_CORE);
    /* the accent action, like Date & Time's Set: LVGL's default button blue and an inherited text colour read poorly
     * (green on green, grey on orange) under the themes */
    lv_color_t acc = ui_current_accent();
    lv_obj_set_style_bg_color(g_btn, acc, 0);
    lv_obj_set_style_bg_opa(g_btn, LV_OPA_COVER, 0);
    g_btnlbl = lv_label_create(g_btn); lv_obj_center(g_btnlbl);
    lv_obj_set_style_text_color(g_btnlbl, theme_on_color(acc), 0);   /* the live accent can be any album colour */

    g_adb_btn = lv_button_create(root);
    lv_obj_set_size(g_adb_btn, 190, 50);
    lv_obj_set_style_shadow_width(g_adb_btn, 0, 0);
    lv_obj_align(g_adb_btn, LV_ALIGN_BOTTOM_MID, 0, -46);
    ui_on(g_adb_btn, adb_btn_cb, LV_EVENT_CLICKED, NULL, "debug_ui.adb_btn", UI_CORE);
    lv_obj_set_style_bg_color(g_adb_btn, acc, 0);
    lv_obj_set_style_bg_opa(g_adb_btn, LV_OPA_COVER, 0);
    g_adb_btnlbl = lv_label_create(g_adb_btn); lv_obj_center(g_adb_btnlbl);
    lv_obj_set_style_text_color(g_adb_btnlbl, theme_on_color(acc), 0);

    lv_obj_add_event_cb(root, root_del_cb, LV_EVENT_DELETE, NULL);

    refresh();
}
