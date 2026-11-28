/* Talk to an FM-1 USB MIDI interface that CoreMIDI never publishes.

   On macOS 26, Melodee enumerates as USB audio plus a MIDI-streaming interface.
   usbaudiod claims the audio interfaces. MIDIServer opens the MIDI interface
   (class 1, subclass 3) as soon as any CoreMIDI client lists ports, publishes
   no port, and keeps it. USBInterfaceOpen and USBInterfaceOpenSeize then both
   return e00002c5, including as root. Open this interface before any CoreMIDI
   call, and do not list MIDI ports while it is being claimed.

   A fast-install reply is one SysEx of about 4701 bytes (4096 data bytes,
   7-bit packed). A short write must not be sent: the loader would keep the
   old sector or reject the frame.

   It does not send the upgrade command. The installer does that, after FLASH
   and its own confirmation.

   usbmidi --check     print YES or NO, then exit
   usbmidi             bridge: first line OPEN or NO
                       stdin  "W <hex>" sends one SysEx, "Q" closes
                       stdout "R <hex>" is one received SysEx, "GONE" means
                       the device left
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>
#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile int stop_flag;

static int prop_int(io_service_t s, CFStringRef key, int *out) {
    CFTypeRef v = IORegistryEntryCreateCFProperty(s, key, kCFAllocatorDefault, 0);
    if (!v) return 0;
    int ok = CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue(v, kCFNumberIntType, out);
    CFRelease(v);
    return ok;
}

static int name_ok(io_service_t s) {
    CFTypeRef v = IORegistryEntryCreateCFProperty(s, CFSTR("USB Product Name"), kCFAllocatorDefault, 0);
    char buf[160];
    if (!v || CFGetTypeID(v) != CFStringGetTypeID() ||
        !CFStringGetCString(v, buf, sizeof buf, kCFStringEncodingUTF8)) {
        if (v) CFRelease(v);
        return 0;
    }
    CFRelease(v);
    for (char *p = buf; *p; p++) *p = (char)tolower((unsigned char)*p);
    return strstr(buf, "fm-1") || strstr(buf, "fm1") || strstr(buf, "melodee") ||
           strstr(buf, "felucca") || strstr(buf, "tonitor") || strstr(buf, "rmplr") ||
           strstr(buf, "update") || strstr(buf, "ota");
}

static int owned(io_service_t s) {
    CFTypeRef v = IORegistryEntryCreateCFProperty(s, CFSTR("UsbExclusiveOwner"), kCFAllocatorDefault, 0);
    if (!v) return 0;
    CFRelease(v);
    return 1;
}

/* vendor 0x1209, audio-class MIDI streaming, a known FM-1 product name.
   A free interface is preferred. Seize cannot take one MIDIServer already
   holds, so the caller must open it before any CoreMIDI client runs. */
static io_service_t find_midi(void) {
    CFMutableDictionaryRef match = IOServiceMatching("IOUSBHostInterface");
    io_iterator_t iter = 0;
    if (!match || IOServiceGetMatchingServices(kIOMainPortDefault, match, &iter)) return 0;
    io_service_t svc, free_one = 0, busy_one = 0;
    while ((svc = IOIteratorNext(iter))) {
        int vid = 0, cls = 0, sub = 0;
        prop_int(svc, CFSTR("idVendor"), &vid);
        prop_int(svc, CFSTR("bInterfaceClass"), &cls);
        prop_int(svc, CFSTR("bInterfaceSubClass"), &sub);
        int ok = vid == 0x1209 && cls == 1 && sub == 3 && name_ok(svc);
        if (getenv("USBMIDI_DEBUG") && vid == 0x1209)
            fprintf(stderr, "vid %d cls %d sub %d nameok %d owned %d\n", vid, cls, sub, name_ok(svc), owned(svc));
        if (ok && !owned(svc) && !free_one) free_one = svc;
        else if (ok && !busy_one) busy_one = svc;
        else IOObjectRelease(svc);
    }
    IOObjectRelease(iter);
    if (free_one) {
        if (busy_one) IOObjectRelease(busy_one);
        return free_one;
    }
    return busy_one;
}

static int pack_sysex(const uint8_t *msg, int n, uint8_t *out, int cap) {
    int o = 0, i = 0;
    while (i < n) {
        int left = n - i, take, cin;
        if (left > 3) { cin = 0x4; take = 3; }
        else if (left == 3) { cin = 0x7; take = 3; }
        else if (left == 2) { cin = 0x6; take = 2; }
        else { cin = 0x5; take = 1; }
        if (o + 4 > cap) return -1;
        out[o] = (uint8_t)cin;
        out[o + 1] = msg[i];
        out[o + 2] = take > 1 ? msg[i + 1] : 0;
        out[o + 3] = take > 2 ? msg[i + 2] : 0;
        o += 4;
        i += take;
    }
    return o;
}

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

struct pipe_pair {
    IOUSBInterfaceInterface190 **intf;
    UInt8 in, out;
    uint8_t acc[2048];
    int an, in_syx;
};

static void emit(const uint8_t *p, int n) {
    fputs("R ", stdout);
    for (int i = 0; i < n; i++) printf("%02x", p[i]);
    fputc('\n', stdout);
    fflush(stdout);
}

static void feed_byte(struct pipe_pair *pp, uint8_t b) {
    if (b >= 0xF8) return;                 /* real-time, including the clock Melodee sends */
    if (b == 0xF0) {
        pp->in_syx = 1;
        pp->an = 0;
        pp->acc[pp->an++] = b;
        return;
    }
    if (!pp->in_syx) return;
    if (pp->an < (int)sizeof pp->acc) pp->acc[pp->an++] = b;
    else pp->in_syx = 0;
    if (b == 0xF7 && pp->in_syx) {
        emit(pp->acc, pp->an);
        pp->in_syx = 0;
    }
}

static void feed_packets(struct pipe_pair *pp, const uint8_t *buf, int n) {
    for (int i = 0; i + 3 < n; i += 4) {
        int cin = buf[i] & 0x0f;
        int take = (cin == 0x4 || cin == 0x7) ? 3 : (cin == 0x6) ? 2 : (cin == 0x5) ? 1 : 0;
        for (int k = 0; k < take; k++) feed_byte(pp, buf[i + 1 + k]);
    }
}

static void *reader(void *arg) {
    struct pipe_pair *pp = arg;
    while (!stop_flag) {
        uint8_t buf[64];
        UInt32 sz = sizeof buf;
        IOReturn kr = (*pp->intf)->ReadPipeTO(pp->intf, pp->in, buf, &sz, 200, 500);
        if (kr == kIOReturnSuccess && sz) feed_packets(pp, buf, (int)sz);
        else if (kr == kIOReturnTimeout || kr == kIOUSBTransactionTimeout || kr == kIOReturnAborted) continue;
        else if (!stop_flag) {
            fputs("GONE\n", stdout);
            fflush(stdout);
            _exit(0);
        }
    }
    return NULL;
}

static int bridge(void) {
    io_service_t svc = find_midi();
    if (!svc) {
        fputs("NO\n", stdout);
        fflush(stdout);
        return 2;
    }
    IOCFPlugInInterface **plug = NULL;
    SInt32 score = 0;
    kern_return_t kr = IOCreatePlugInInterfaceForService(svc, kIOUSBInterfaceUserClientTypeID,
                                                          kIOCFPlugInInterfaceID, &plug, &score);
    IOObjectRelease(svc);
    if (kr || !plug) {
        fputs("NO\n", stdout);
        fflush(stdout);
        return 3;
    }
    struct pipe_pair pp = {0};
    HRESULT hr = (*plug)->QueryInterface(plug, CFUUIDGetUUIDBytes(kIOUSBInterfaceInterfaceID190), (LPVOID *)&pp.intf);
    (*plug)->Release(plug);
    if (hr || !pp.intf) {
        fputs("NO\n", stdout);
        fflush(stdout);
        return 3;
    }
    /* MIDIServer often already has the interface and still publishes no port. */
    IOReturn opened = (*pp.intf)->USBInterfaceOpen(pp.intf);
    if (opened)
        opened = (*pp.intf)->USBInterfaceOpenSeize(pp.intf);
    if (opened) {
        fprintf(stderr, "open %x\n", opened);
        (*pp.intf)->Release(pp.intf);
        fputs("NO\n", stdout);
        fflush(stdout);
        return 4;
    }
    UInt8 nend = 0;
    (*pp.intf)->GetNumEndpoints(pp.intf, &nend);
    for (UInt8 i = 1; i <= nend; i++) {
        UInt8 dir = 0, num = 0, type = 0, interval = 0;
        UInt16 mps = 0;
        if ((*pp.intf)->GetPipeProperties(pp.intf, i, &dir, &num, &type, &mps, &interval)) continue;
        if (type != kUSBBulk) continue;
        if (dir == kUSBIn) pp.in = i;
        if (dir == kUSBOut) pp.out = i;
    }
    if (!pp.in || !pp.out) {
        (*pp.intf)->USBInterfaceClose(pp.intf);
        (*pp.intf)->Release(pp.intf);
        fputs("NO\n", stdout);
        fflush(stdout);
        return 5;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, reader, &pp)) {
        (*pp.intf)->USBInterfaceClose(pp.intf);
        (*pp.intf)->Release(pp.intf);
        fputs("NO\n", stdout);
        fflush(stdout);
        return 6;
    }
    fputs("OPEN\n", stdout);
    fflush(stdout);

    /* 4701-byte SysEx is 9402 hex digits, plus "W " and the newline. */
    char line[24576];
    while (fgets(line, sizeof line, stdin)) {
        size_t len = strlen(line);
        if (len && line[len - 1] != '\n') {
            int c;
            while ((c = fgetc(stdin)) != EOF && c != '\n') {}
            fprintf(stderr, "sysex line too long\n");
            fputs("GONE\n", stdout);
            fflush(stdout);
            stop_flag = 1;
            break;
        }
        if (line[0] == 'Q') break;
        if (line[0] != 'W') continue;
        const char *h = line + 1;
        while (*h == ' ') h++;
        uint8_t msg[8192], pkt[12288];
        int n = 0, hi = -1, overflow = 0;
        for (const char *p = h; *p && *p != '\n'; p++) {
            int v = hexval(*p);
            if (v < 0) continue;
            if (hi < 0) hi = v;
            else {
                if (n >= (int)sizeof msg) overflow = 1;
                else msg[n++] = (uint8_t)((hi << 4) | v);
                hi = -1;
            }
        }
        int pn = overflow || hi >= 0 ? -1 : pack_sysex(msg, n, pkt, (int)sizeof pkt);
        if (pn < 0) fprintf(stderr, "sysex does not fit (%d bytes)\n", n);
        if (pn < 0 || (*pp.intf)->WritePipeTO(pp.intf, pp.out, pkt, (UInt32)pn, 500, 2000)) {
            fputs("GONE\n", stdout);
            fflush(stdout);
            stop_flag = 1;
            break;
        }
    }
    stop_flag = 1;
    (*pp.intf)->USBInterfaceClose(pp.intf);
    pthread_join(th, NULL);
    (*pp.intf)->Release(pp.intf);
    return 0;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 1 && strcmp(argv[1], "--check") == 0) {
        io_service_t svc = find_midi();
        if (!svc) {
            fputs("NO\n", stdout);
            return 1;
        }
        IOObjectRelease(svc);
        fputs("YES\n", stdout);
        return 0;
    }
    return bridge();
}
