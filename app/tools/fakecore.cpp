// Test stand-in for uxplay.exe: same window hosting, events and capture code, but the "phone" is
// generated here: a white flash and a beep at every full second, AAC-ELD sound like an iPhone's.
// FAKE_STILL=1: no frames and no sound between seconds 3 and 6 after connecting.
// FAKE_TONE=1: sound without pauses, to see what is missing at the start of a file.
// FAKE_ENC=<element>: encoder of the "phone"; not mfh264enc, to see how slowly the recorder's own one starts.
// Follows "s <w>x<h>" and "fps <n>" of the option file; FAKE_MAX=1080 ignores a larger size, as an iPhone may.
// Command "rotate" switches between portrait and landscape.
#include "../../uxplay-src/lib/app_host.h"
#include "../../uxplay-src/renderers/capture.h"
#include <gst/app/gstappsrc.h>
#include <gst/video/videooverlay.h>
#include <fdk-aac/aacenc_lib.h>
#include <atomic>
#include <cmath>
#include <fstream>
#include <string>
#include <thread>
#include <vector>
static std::atomic<bool> landscape{false}, stop{false};
static uint64_t now() { return (uint64_t) g_get_real_time() * 1000; }
static void quit() { stop = true; capture_detach(); capture_wait(); printf("bye\n"); fflush(stdout); ExitProcess(0); }
static void on_event(const char *e, const char *a) { app_host::event("%s|%s", e, a); }
static void command(const char *n, const char *a) {
    if (!strcmp(n, "snapshot")) capture_snapshot(a);
    else if (!strcmp(n, "record")) capture_start(a);
    else if (!strcmp(n, "stop-record")) capture_stop();
    else if (!strcmp(n, "rotate")) landscape = !landscape;
}
static bool still(uint64_t start, uint64_t t) { return getenv("FAKE_STILL") && t > start + 6000000000ull && t < start + 9000000000ull; }
static const uint64_t AHEAD = 95000000;   // iPhone timestamps lie in the future
static void sound(uint64_t start) {
    HANDLE_AACENCODER e; aacEncOpen(&e, 0, 2);
    aacEncoder_SetParam(e, AACENC_AOT, 39); aacEncoder_SetParam(e, AACENC_SAMPLERATE, 44100); aacEncoder_SetParam(e, AACENC_CHANNELMODE, MODE_2);
    aacEncoder_SetParam(e, AACENC_BITRATE, 128000); aacEncoder_SetParam(e, AACENC_TRANSMUX, 0); aacEncoder_SetParam(e, AACENC_GRANULE_LENGTH, 480);
    if (aacEncEncode(e, 0, 0, 0, 0)) { fprintf(stderr, "ERR encoder\n"); return; }
    AACENC_InfoStruct i; aacEncInfo(e, &i);
    fprintf(stderr, "ELD config %02x%02x%02x%02x frame %d delay %d\n", i.confBuf[0], i.confBuf[1], i.confBuf[2], i.confBuf[3], i.frameLength, i.nDelay); fflush(stderr);
    uint64_t n = 0;
    while (!stop) {
        std::vector<int16_t> pcm(960);
        for (int k = 0; k < 480; k++) { double t = (start + AHEAD) / 1e9 + (n * 480 + k) / 44100.0; double f = t - floor(t); int16_t v = f < 0.1 || getenv("FAKE_TONE") ? (int16_t) (12000 * sin(6283.185 * f)) : 0; pcm[2 * k] = pcm[2 * k + 1] = v; }
        uint64_t send = start + n * 480 * 1000000000ull / 44100; while (now() < send) Sleep(1);
        void *ib = pcm.data(); int id = IN_AUDIO_DATA, is = 1920, ie = 2; AACENC_BufDesc in{1, &ib, &id, &is, &ie};
        uint8_t out[2048]; void *ob = out; int od = OUT_BITSTREAM_DATA, os = 2048, oe = 1; AACENC_BufDesc o{1, &ob, &od, &os, &oe};
        AACENC_InArgs ia{960, 0}; AACENC_OutArgs oa{}; 
        aacEncEncode(e, &in, &o, &ia, &oa);
        uint64_t pts = send + AHEAD - i.nDelay * 1000000000ull / 44100;
        if (oa.numOutBytes > 0 && !still(start, send)) capture_push_audio(out, oa.numOutBytes, pts);
        n++;
    }
}
int main(int argc, char **argv) {
    std::ifstream f(argv[2]); std::string l; uintptr_t w = 0; bool pin = false; int64_t offset = 0; int SW = 1920, SH = 1080, FPS = 60;
    while (std::getline(f, l)) { if (l.rfind("apphost ", 0) == 0) w = app_host::create_window(strtoull(l.c_str() + 8, 0, 10)); if (l == "pin") pin = true; sscanf(l.c_str(), "s %dx%d", &SW, &SH); sscanf(l.c_str(), "fps %d", &FPS); if (l.rfind("lowlat ", 0) == 0) offset = atoll(l.c_str() + 7) * 1000000; }
    if (!w && !getenv("FAKE_NOWINDOW")) return 3;
    if (getenv("FAKE_MAX") && SH > atoi(getenv("FAKE_MAX"))) { SH = atoi(getenv("FAKE_MAX")); SW = SH * 16 / 9; }
    app_host::enabled = true; gst_init(0, 0); capture_init(on_event, offset);
    app_host::watch_stdin(quit, command);
    app_host::event("ready"); Sleep(2000);
    app_host::event("client|iPhone thử nghiệm|iPhone15,2");
    if (pin) { app_host::event("pin|0427"); Sleep(5000); }
    GError *err = 0;
    GstElement *p = gst_parse_launch((std::string("appsrc name=v format=time is-live=true ! ") + (getenv("FAKE_ENC") ? getenv("FAKE_ENC") : "mfh264enc low-latency=true bitrate=8000") + " ! h264parse ! d3d12h264dec ! videoconvert ! videoscale ! d3d12videosink name=s sync=true max-lateness=-1 qos=false").c_str(), &err);
    if (err) { fprintf(stderr, "ERR %s\n", err->message); return 4; }
    GstClock *c = gst_system_clock_obtain(); g_object_set(c, "clock-type", GST_CLOCK_TYPE_REALTIME, NULL); gst_pipeline_use_clock(GST_PIPELINE(p), c); gst_pipeline_set_latency(GST_PIPELINE(p), 0);
    gst_bus_set_sync_handler(gst_element_get_bus(p), [](GstBus *, GstMessage *m, gpointer d) {
        if (d && gst_is_video_overlay_prepare_window_handle_message(m)) { gst_video_overlay_set_window_handle(GST_VIDEO_OVERLAY(GST_MESSAGE_SRC(m)), (guintptr) d); return GST_BUS_DROP; }
        if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_ERROR) { GError *e; gst_message_parse_error(m, &e, 0); fprintf(stderr, "ERR %s\n", e->message); fflush(stderr); }
        return GST_BUS_PASS; }, (gpointer) w, 0);
    GstElement *src = gst_bin_get_by_name(GST_BIN(p), "v"), *sink = gst_bin_get_by_name(GST_BIN(p), "s");
    app_host::event("video|%d|%d", (SH * 498 / 1080) & ~1, SH);
    gst_element_set_state(p, GST_STATE_PLAYING); Sleep(200);
    capture_attach(sink);
    uint64_t start = now(); std::thread(sound, start).detach();
    int cw = 0; uint64_t crash = getenv("FAKE_CRASH") ? 6000000000ull : UINT64_MAX;
    for (uint64_t n = 0; ; n++) {
        uint64_t send = start + n * 1000000000ull / FPS; while (now() < send) Sleep(1);
        if (send - start > crash) { fprintf(stderr, "simulated crash\n"); fflush(stderr); return 1; }
        if (stop || still(start, send)) continue;
        int W = landscape ? SW : (SH * 498 / 1080) & ~1, H = landscape ? (SW * 7 / 15) & ~15 : SH;
        if (W != cw) { cw = W; GstCaps *k = gst_caps_new_simple("video/x-raw", "format", G_TYPE_STRING, "NV12", "width", G_TYPE_INT, W, "height", G_TYPE_INT, H, "framerate", GST_TYPE_FRACTION, 60, 1, NULL); gst_app_src_set_caps(GST_APP_SRC(src), k); gst_caps_unref(k); }
        uint64_t t = send + AHEAD; int stride = (W + 3) & ~3; size_t y = (size_t) stride * H;
        GstBuffer *b = gst_buffer_new_allocate(0, y * 3 / 2, 0);
        gst_buffer_memset(b, 0, t % 1000000000ull < 100000000ull ? 235 : 60, y); gst_buffer_memset(b, y, 128, y / 2);
        for (int r = (int) (n * 6 % (H - 20)), k = 0; k < 20; k++) gst_buffer_memset(b, (size_t) stride * (r + k), 180, W);   // moving bar
        GstClockTime base = gst_element_get_base_time(sink); uint64_t due = t + offset;
        GST_BUFFER_PTS(b) = due > base ? due - base : 0;
        gst_app_src_push_buffer(GST_APP_SRC(src), b);
    }
}
