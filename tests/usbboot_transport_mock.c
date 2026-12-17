/* SPDX-License-Identifier: GPL-3.0-or-later - native harness, no USB I/O. */
#define clock_gettime mock_clock_gettime
#define nanosleep mock_nanosleep
#define sleep mock_sleep
#define main usbboot_main
#include "../src/usbboot/usbboot.c"
#undef main
static uint64_t ticks;
static int scenario, scans, calls, controls;
static unsigned int previous_timeout = BULK_MS + 1;
static libusb_device *devices[] = {(void*)1, (void*)2, NULL};

/* Simulated mask-ROM state for scenario >= 30 (--flash-session tests) */
static uint32_t sim_addr, sim_len;
static uint8_t sim_status[16384], sim_plan[256], sim_diag[20];
static uint8_t *sim_spl, *sim_writer, *sim_img;
static size_t sim_spl_len, sim_writer_len, sim_img_len;
static int sim_step, sim_start1_calls, sim_wait_ready_calls, sim_flush_calls;
static int sim_pipe_inflight, sim_pipe_max_inflight, sim_pipe_calls;
static size_t sim_pipe_bytes;
static int sim_pipe_max_chunk;
struct sim_qnode { struct libusb_transfer *xfr; int cancelled; struct sim_qnode *next; };
static struct sim_qnode *sim_qhead, *sim_qtail;

static void sim_put32(uint8_t *buf, size_t idx, uint32_t v)
{
    uint8_t *p = buf + idx * 4;
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint32_t sim_get32(const uint8_t *buf, size_t idx)
{
    const uint8_t *p = buf + idx * 4;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void sim_advance_writer(void)
{
    sim_step++;
    sim_put32(sim_status, 0, 0x53574644u);
    sim_put32(sim_status, 1, 2u);
    sim_put32(sim_status, 5, (uint32_t)sim_step);
    uint32_t nblocks = sim_get32(sim_plan, 4);
    uint32_t total_bytes = nblocks * 131072u;
    if(scenario == 31) {
        if(sim_step == 1) { sim_put32(sim_status, 2, 1u); } /* ST_GATE */
        else { sim_put32(sim_status, 2, 15u); sim_put32(sim_status, 3, 7u); sim_put32(sim_status, 4, 1u); sim_put32(sim_status, 6, 0u); }
        return;
    }
    switch(sim_step) {
        case 1: sim_put32(sim_status, 2, 1u); sim_put32(sim_status, 22, total_bytes); break; /* ST_GATE */
        case 2: sim_put32(sim_status, 2, 2u); sim_put32(sim_status, 21, 0u); break; /* ST_IMAGE */
        case 3: sim_put32(sim_status, 2, 3u); sim_put32(sim_status, 21, total_bytes); break; /* ST_SCAN */
        case 4: sim_put32(sim_status, 2, 4u); sim_put32(sim_status, 14, 0u); break; /* ST_WRITE */
        case 5: sim_put32(sim_status, 2, 5u); sim_put32(sim_status, 6, 1u); sim_put32(sim_status, 14, nblocks); sim_put32(sim_status, 15, nblocks); sim_put32(sim_status, 21, 0u); break; /* ST_FINAL */
        default: sim_put32(sim_status, 2, 6u); sim_put32(sim_status, 21, total_bytes); break; /* ST_DONE */
    }
}
int mock_clock_gettime(clockid_t id, struct timespec *ts) {
    ts->tv_sec = ticks / 1000; ts->tv_nsec = ticks % 1000 * 1000000; return 0;
}
int mock_nanosleep(const struct timespec *a, struct timespec *b) { ticks += 100; return 0; }
unsigned int mock_sleep(unsigned int seconds) {
    fprintf(stderr, "wait=%u\n", seconds); ticks += seconds * 1000; return 0;
}
int libusb_init(libusb_context **ctx) { return 0; }
void libusb_exit(libusb_context *ctx) {}
ssize_t libusb_get_device_list(libusb_context *ctx, libusb_device ***out) {
    *out = devices; ++scans;
    fprintf(stderr, "scan=%d\n", scans);
    if(scenario == 22 && controls) return LIBUSB_ERROR_IO;
    if(scenario == 10 || (scenario == 7 && scans < 4)) return 0;
    return scenario == 9 ? 2 : 1;
}
void libusb_free_device_list(libusb_device **d, int unref) {}
int libusb_get_device_descriptor(libusb_device *d, struct libusb_device_descriptor *desc) {
    if(scenario == 14 || (scenario == 23 && controls)) return -1;
    desc->idVendor = 0xa108; desc->idProduct = 0xeaef; return 0;
}
uint8_t libusb_get_bus_number(libusb_device *d) { return scenario == 16 ? 2 : 1; }
uint8_t libusb_get_device_address(libusb_device *d) { return 9; }
int libusb_get_port_numbers(libusb_device *d, uint8_t *ports, int len) {
    ports[0] = scenario == 8 ? 2 : 1;
    return scenario == 15 || (scenario == 24 && controls) ? 0 : 1;
}
int libusb_open(libusb_device *d, libusb_device_handle **h) { *h = (void*)1; return 0; }
void libusb_close(libusb_device_handle *h) {}
int libusb_claim_interface(libusb_device_handle *h, int i) { return 0; }
int libusb_release_interface(libusb_device_handle *h, int i) { return 0; }
int libusb_control_transfer(libusb_device_handle *h, uint8_t type, uint8_t req,
    uint16_t value, uint16_t index, unsigned char *data, uint16_t len, unsigned int timeout) {
    if(req == LIBUSB_REQUEST_GET_CONFIGURATION) {
        fprintf(stderr, "get-configuration\n");
        *data = 1; return scenario == 7 ? LIBUSB_ERROR_NO_DEVICE : 1;
    }
    ++controls;
    fprintf(stderr, "control=%u call=%d\n", req, controls);
    if(scenario >= 30) {
        uint32_t param = ((uint32_t)value << 16) | index;
        if(req == VR_GET_CPU_INFO) {
            int give = len < 5 ? len : 5;
            memcpy(data, "X2000", (size_t)give);
            return give;
        }
        if(req == VR_SET_DATA_ADDRESS) {
            if(param == 0 && timeout >= 60000) {
                sim_wait_ready_calls++;
                fprintf(stderr, "wait-ready timeout=%u\n", timeout);
            } else {
                sim_addr = param;
            }
            return 0;
        }
        if(req == VR_SET_DATA_LENGTH) { sim_len = param; return 0; }
        if(req == VR_FLUSH_CACHES) { sim_flush_calls++; return 0; }
        if(req == VR_PROGRAM_START1) {
            sim_start1_calls++;
            fprintf(stderr, "sim-start1 addr=0x%08x\n", param);
            if(param == 0xb2401800u) {
                sim_put32(sim_diag, 0, 0xD1A6C0DEu);
                sim_put32(sim_diag, 1, 5u);
                sim_put32(sim_diag, 2, scenario == 32 ? 30u : 0u);
                sim_put32(sim_diag, 3, scenario == 32 ? 0xdeadbeefu : 0u);
                sim_put32(sim_diag, 4, scenario == 32 ? 1u : 0u);
            } else if(param == 0xa0c00000u) {
                sim_advance_writer();
            }
            return 0;
        }
        return 0;
    }
    if(scenario == 11 || scenario == 21) return LIBUSB_ERROR_TIMEOUT;
    if(data) memset(data, 'X', len);
    return len;
}
int libusb_bulk_transfer(libusb_device_handle *h, unsigned char endpoint,
    unsigned char *data, int len, int *actual, unsigned int timeout) {
    ++calls;
    if(scenario >= 30) {
        *actual = len;
        if(endpoint == (LIBUSB_ENDPOINT_OUT | 1)) {
            if(sim_addr == 0xb2401000u) {
                free(sim_spl); sim_spl = malloc(len); memcpy(sim_spl, data, len); sim_spl_len = (size_t)len;
            } else if(sim_addr == 0xa0c00000u) {
                free(sim_writer); sim_writer = malloc(len); memcpy(sim_writer, data, len); sim_writer_len = (size_t)len;
            } else if(sim_addr == 0xa0b00000u && len <= 256) {
                memcpy(sim_plan, data, len);
            } else if(sim_addr == 0xa0a00000u && len <= (int)sizeof(sim_status)) {
                memcpy(sim_status, data, len);
            }
        } else {
            int give = (int)sim_len;
            if(give > len) give = len;
            *actual = give;
            if(sim_addr == 0xb2401000u && sim_spl && (size_t)give <= sim_spl_len) memcpy(data, sim_spl, (size_t)give);
            else if(sim_addr == 0xb24017c0u && (size_t)give <= sizeof(sim_diag)) memcpy(data, sim_diag, (size_t)give);
            else if(sim_addr == 0xa0c00000u && sim_writer && (size_t)give <= sim_writer_len) memcpy(data, sim_writer, (size_t)give);
            else if(sim_addr == 0xa0b00000u && (size_t)give <= sizeof(sim_plan)) memcpy(data, sim_plan, (size_t)give);
            else if(sim_addr == 0xa0a00000u && (size_t)give <= sizeof(sim_status)) memcpy(data, sim_status, (size_t)give);
            else memset(data, 0, (size_t)give);
        }
        return 0;
    }
    if(timeout == BULK_MS) previous_timeout = BULK_MS + 1;
    if(len > BULK_BYTES || !timeout || timeout > previous_timeout) abort();
    previous_timeout = timeout;
    *actual = len > 3 ? 3 : len;
    ticks += scenario == 6 ? 300000 : 1;
    fprintf(stderr, "bulk-call=%d endpoint=%u\n", calls, endpoint);
    if(scenario == 19 && calls == 2) return LIBUSB_ERROR_TIMEOUT;
    if(scenario == 2) return LIBUSB_ERROR_TIMEOUT;
    if(scenario == 3) *actual = 0;
    if(scenario == 4) *actual = -1;
    if(scenario == 5) *actual = len + 1;
    if(scenario == 17) return LIBUSB_ERROR_NO_DEVICE;
    if(scenario == 18) return 1;
    memset(data, 'X', *actual); return 0;
}
struct libusb_transfer * LIBUSB_CALL libusb_alloc_transfer(int iso_packets) {
    (void)iso_packets;
    return calloc(1, sizeof(struct libusb_transfer));
}
void LIBUSB_CALL libusb_free_transfer(struct libusb_transfer *xfr) { free(xfr); }
int LIBUSB_CALL libusb_submit_transfer(struct libusb_transfer *xfr) {
    struct sim_qnode *n = calloc(1, sizeof(*n));
    n->xfr = xfr;
    if(!sim_qtail) sim_qhead = sim_qtail = n;
    else { sim_qtail->next = n; sim_qtail = n; }
    sim_pipe_inflight++;
    if(sim_pipe_inflight > sim_pipe_max_inflight) sim_pipe_max_inflight = sim_pipe_inflight;
    if(xfr->length > sim_pipe_max_chunk) sim_pipe_max_chunk = xfr->length;
    return 0;
}
int LIBUSB_CALL libusb_cancel_transfer(struct libusb_transfer *xfr) {
    for(struct sim_qnode *p = sim_qhead; p; p = p->next) {
        if(p->xfr == xfr) { p->cancelled = 1; fprintf(stderr, "pipe-cancel\n"); break; }
    }
    return 0;
}
int LIBUSB_CALL libusb_handle_events_timeout_completed(libusb_context *ctx, struct timeval *tv, int *completed) {
    (void)ctx; (void)tv; (void)completed;
    struct sim_qnode *n = sim_qhead;
    if(!n) return 0;
    sim_qhead = n->next;
    if(!sim_qhead) sim_qtail = NULL;
    struct libusb_transfer *xfr = n->xfr;
    int cancelled = n->cancelled;
    free(n);
    sim_pipe_inflight--;
    sim_pipe_calls++;
    if(cancelled) {
        xfr->status = LIBUSB_TRANSFER_CANCELLED;
        xfr->actual_length = 0;
    } else if(scenario == 33 && sim_pipe_calls == 3) {
        xfr->status = LIBUSB_TRANSFER_ERROR;
        xfr->actual_length = 0;
    } else {
        xfr->status = LIBUSB_TRANSFER_COMPLETED;
        xfr->actual_length = xfr->length;
        sim_pipe_bytes += (size_t)xfr->length;
        sim_img = realloc(sim_img, sim_pipe_bytes);
        memcpy(sim_img + sim_pipe_bytes - xfr->length, xfr->buffer, (size_t)xfr->length);
        sim_img_len = sim_pipe_bytes;
    }
    ticks += 10;
    xfr->callback(xfr);
    return 0;
}
int main(int argc, char **argv) {
    scenario = atoi(argv[1]);
    if(scenario == 13 || scenario == 19 || scenario >= 22) {
        int rc = usbboot_main(argc - 1, argv + 1);
        if(scenario >= 30) {
            fprintf(stderr, "pipe-summary calls=%d bytes=%zu max_chunk=%d max_inflight=%d flush=%d start1=%d wait_ready=%d\n",
                    sim_pipe_calls, sim_pipe_bytes, sim_pipe_max_chunk, sim_pipe_max_inflight,
                    sim_flush_calls, sim_start1_calls, sim_wait_ready_calls);
        }
        return rc;
    }
    apply_cpu_profile("x2000");
    g_usb_dev = (void*)1;
    if(scenario >= 7 && scenario <= 10 || scenario >= 14 && scenario <= 16) {
        saved_location = true; saved_bus = 1; saved_depth = 1; saved_ports[0] = 1;
        stage1_pending = true; observe_stage1(); open_usb();
        fprintf(stderr, "reconnect-ms=%llu\n", (unsigned long long)ticks);
    } else if(scenario == 11 || scenario == 12 || scenario == 21) {
        g_cmd_retries = 5;
        observe_spl = true;
        if(scenario == 11) jz_program_start2(0xa0c00030);
        else jz_program_start1(0xb2401800);
    } else {
        unsigned char data[10] = {0};
        if(atoi(argv[2])) bulk_transfer_in(data, sizeof(data));
        else bulk_transfer_out(data, sizeof(data));
    }
    return 0;
}
