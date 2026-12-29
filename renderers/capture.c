/*
 * AirMirror addition to UxPlay (GPLv3 or later): screenshots and recording of the mirrored screen.
 *
 * The client sends a full (IDR) frame only when it connects, so its H.264 stream cannot be cut
 * into a file that starts later: decoded frames are encoded again instead.
 *
 * Every recorded file is a "segment".  Video and audio are both placed on the client's clock.
 * The client sends no video while its screen is still and no audio while it is silent, but an MP4
 * needs both, so a ticker thread repeats the last frame and fills in silence.
 */
#include <gst/app/gstappsink.h>
#include <gst/app/gstappsrc.h>
#include <gst/gst.h>
#include <glib/gstdio.h>
#include <string.h>
#include "capture.h"

#define RATE 44100
#define FRAME_BYTES 4                              /* 16 bit stereo */
#define STILL_AFTER (300 * GST_MSECOND)            /* later than any normal network delay */
#define SILENCE_AFTER (500 * GST_MSECOND)
#define AUDIO_SLACK (40 * GST_MSECOND)             /* timestamp jitter that is not corrected */

static const char eld_caps[] = "audio/mpeg,mpegversion=(int)4,channels=(int)2,rate=(int)44100,"
                               "stream-format=raw,codec_data=(buffer)f8e85000";

typedef struct {
    GMutex lock;
    GstElement *encode, *video_src, *audio_src;
    GstElement *decode, *eld_src;
    GThread *ticker;
    gboolean stopping;
    char *path;
    GstClockTime start;                            /* real time of the first frame */
    GstClockTime last_video;                       /* pts of the newest frame */
    GstBuffer *last_frame;
    guint64 samples;                               /* audio samples written so far */
} segment_t;

static GMutex lock;                                /* protects everything below */
static capture_event_cb notify;
static int64_t offset;
static GstElement *sink;
static GstPad *sink_pad;
static gulong probe_id;
static segment_t *segment;
static char *base_path;                            /* not NULL while recording */
static int part;
static int caps_width, caps_height;
static GQueue recent_audio = G_QUEUE_INIT;         /* packets of the last second, PTS = client's time */
static int shown_width, shown_height;              /* for the "stats" event */
static guint shown_frames;
static gint64 shown_since;
static GCond finished;
static int unfinished;

static GstClockTime now_ns(void) {
    return (GstClockTime) g_get_real_time() * 1000;
}

static void emit(const char *event, const char *arg) {
    if (notify) notify(event, arg);
}

/* ---- audio: called with s->lock held ---- */

static void write_pcm(segment_t *s, const guint8 *data, guint64 count) {
    if (!count) return;
    GstBuffer *b = gst_buffer_new_allocate(NULL, count * FRAME_BYTES, NULL);
    if (data) {
        gst_buffer_fill(b, 0, data, count * FRAME_BYTES);
    } else {
        gst_buffer_memset(b, 0, 0, count * FRAME_BYTES);
    }
    GST_BUFFER_PTS(b) = gst_util_uint64_scale(s->samples, GST_SECOND, RATE);
    GST_BUFFER_DURATION(b) = gst_util_uint64_scale(count, GST_SECOND, RATE);
    s->samples += count;
    gst_app_src_push_buffer(GST_APP_SRC(s->audio_src), b);
}

static void fill_silence(segment_t *s, GstClockTime until) {
    guint64 target = gst_util_uint64_scale(until, RATE, GST_SECOND);
    while (s->samples < target) {
        write_pcm(s, NULL, MIN(target - s->samples, RATE / 10));
    }
}

static GstFlowReturn on_pcm(GstAppSink *appsink, gpointer data) {
    segment_t *s = data;
    GstSample *sample = gst_app_sink_pull_sample(appsink);
    if (!sample) return GST_FLOW_OK;
    GstBuffer *b = gst_sample_get_buffer(sample);
    GstMapInfo map;
    if (GST_BUFFER_PTS_IS_VALID(b) && gst_buffer_map(b, &map, GST_MAP_READ)) {
        GstClockTime pts = GST_BUFFER_PTS(b);
        guint64 count = map.size / FRAME_BYTES, skip = 0;
        g_mutex_lock(&s->lock);
        if (!s->stopping) {
            GstClockTime written = gst_util_uint64_scale(s->samples, GST_SECOND, RATE);
            if (pts > written + AUDIO_SLACK) {
                fill_silence(s, pts);
            } else if (pts + AUDIO_SLACK < written) {
                skip = gst_util_uint64_scale(written - pts, RATE, GST_SECOND);
            }
            if (skip < count) write_pcm(s, map.data + skip * FRAME_BYTES, count - skip);
        }
        g_mutex_unlock(&s->lock);
        gst_buffer_unmap(b, &map);
    }
    gst_sample_unref(sample);
    return GST_FLOW_OK;
}

/* ---- video: called with s->lock held ---- */

static void write_frame(segment_t *s, GstBuffer *frame, GstClockTime pts) {
    if (s->last_frame && pts <= s->last_video) return;
    GstBuffer *b = gst_buffer_copy(frame);         /* shares the picture memory */
    GST_BUFFER_PTS(b) = pts;
    GST_BUFFER_DTS(b) = GST_CLOCK_TIME_NONE;
    GST_BUFFER_DURATION(b) = GST_CLOCK_TIME_NONE;
    s->last_video = pts;
    gst_buffer_replace(&s->last_frame, frame);
    gst_app_src_push_buffer(GST_APP_SRC(s->video_src), b);
}

static gpointer ticker_thread(gpointer data) {
    segment_t *s = data;
    for (;;) {
        g_usleep(100000);
        g_mutex_lock(&s->lock);
        if (s->stopping) {
            g_mutex_unlock(&s->lock);
            return NULL;
        }
        GstClockTime now = now_ns();
        GstClockTime elapsed = now > s->start ? now - s->start : 0;
        if (elapsed > s->last_video + STILL_AFTER + 100 * GST_MSECOND) {
            write_frame(s, s->last_frame, elapsed - STILL_AFTER);
        }
        if (elapsed > SILENCE_AFTER) fill_silence(s, elapsed - SILENCE_AFTER);
        g_mutex_unlock(&s->lock);
    }
}

/* ---- segments ---- */

static void segment_free(segment_t *s) {
    if (s->encode) gst_element_set_state(s->encode, GST_STATE_NULL);
    if (s->decode) gst_element_set_state(s->decode, GST_STATE_NULL);
    gst_clear_object(&s->video_src);
    gst_clear_object(&s->audio_src);
    gst_clear_object(&s->eld_src);
    gst_clear_object(&s->encode);
    gst_clear_object(&s->decode);
    gst_buffer_replace(&s->last_frame, NULL);
    g_mutex_clear(&s->lock);
    g_free(s->path);
    g_free(s);
}

/* the element with its settings for a picture of that many pixels; free it */
static char *find_encoder(guint64 pixels) {
    static const char *choices[][2] = {
        { "mfh264enc", "mfh264enc rc-mode=uvbr bitrate=%u000 max-bitrate=%u000 gop-size=120" },
        { "openh264enc", "openh264enc bitrate=%u000000 max-bitrate=%u000000 gop-size=120" },
    };
    /* 10 Mbit/s up to 1080p (1920x886 on an iPhone), more for larger pictures */
    guint mbit = (guint) CLAMP(pixels * 10 / (1920 * 886), 10, 40);
    for (guint i = 0; i < G_N_ELEMENTS(choices); i++) {
        GstElement *e = gst_element_factory_make(choices[i][0], NULL);
        if (!e) continue;
        gboolean ok = gst_element_set_state(e, GST_STATE_READY) != GST_STATE_CHANGE_FAILURE;
        gst_element_set_state(e, GST_STATE_NULL);
        gst_object_unref(e);
        if (ok) return g_strdup_printf(choices[i][1], mbit, 2 * mbit);
    }
    return NULL;
}

/* The encoder answers this query only when it has started, which would block the frames before the queue. */
static GstPadProbeReturn drop_allocation_query(GstPad *pad, GstPadProbeInfo *info, gpointer data) {
    return GST_QUERY_TYPE(GST_PAD_PROBE_INFO_QUERY(info)) == GST_QUERY_ALLOCATION ? GST_PAD_PROBE_DROP : GST_PAD_PROBE_OK;
}

static segment_t *segment_new(const char *path, GstCaps *caps, GstBuffer *frame, GstClockTime start) {
    int width = 0, height = 0;
    gst_structure_get_int(gst_caps_get_structure(caps, 0), "width", &width);
    gst_structure_get_int(gst_caps_get_structure(caps, 0), "height", &height);
    char *encoder = find_encoder((guint64) width * height);
    if (!encoder) return NULL;
    GError *error = NULL;
    segment_t *s = g_new0(segment_t, 1);
    g_mutex_init(&s->lock);
    s->path = g_strdup(path);
    s->start = start;

    /* Few frames wait in graphics memory, because the decoder needs those buffers back.
     * While the encoder starts, new frames are dropped, not the first: some players ignore a late start. */
    char *launch = g_strdup_printf(
        "appsrc name=v format=time is-live=true max-buffers=4 max-bytes=0 leaky-type=upstream "
        "! d3d12download ! videoconvert ! video/x-raw,format=%s ! queue name=q max-size-buffers=30 max-size-bytes=0 max-size-time=0 "
        "! %s ! h264parse ! queue max-size-buffers=0 max-size-bytes=0 max-size-time=0 ! mux. "
        "appsrc name=a format=time is-live=true caps=audio/x-raw,format=S16LE,layout=interleaved,rate=44100,channels=2 "
        "! audioconvert ! avenc_aac bitrate=192000 ! aacparse ! queue max-size-buffers=0 max-size-bytes=0 max-size-time=0 ! mux. "
        /* written in pieces, so that a crash does not lose the recording */
        "mp4mux name=mux fragment-duration=2000 fragment-mode=first-moov-then-finalise ! filesink name=f",
        g_str_has_prefix(encoder, "mf") ? "NV12" : "I420", encoder);
    s->encode = gst_parse_launch(launch, &error);
    g_free(launch);
    g_free(encoder);
    if (!error) {
        s->decode = gst_parse_launch("appsrc name=e format=time is-live=true ! avdec_aac ! audioconvert ! audioresample "
                                     "! audio/x-raw,format=S16LE,layout=interleaved,rate=44100,channels=2 "
                                     "! appsink name=p sync=false", &error);
    }
    if (error) {
        emit("capture-error", error->message);
        g_clear_error(&error);
        segment_free(s);
        return NULL;
    }
    s->video_src = gst_bin_get_by_name(GST_BIN(s->encode), "v");
    s->audio_src = gst_bin_get_by_name(GST_BIN(s->encode), "a");
    s->eld_src = gst_bin_get_by_name(GST_BIN(s->decode), "e");

    GstElement *queue = gst_bin_get_by_name(GST_BIN(s->encode), "q");
    GstPad *queue_pad = gst_element_get_static_pad(queue, "sink");
    gst_pad_add_probe(queue_pad, GST_PAD_PROBE_TYPE_QUERY_DOWNSTREAM, drop_allocation_query, NULL, NULL);
    gst_object_unref(queue_pad);
    gst_object_unref(queue);

    GstElement *file = gst_bin_get_by_name(GST_BIN(s->encode), "f");
    g_object_set(file, "location", path, NULL);
    gst_object_unref(file);

    GstCaps *fixed = gst_caps_copy(caps);          /* the encoder needs a nominal frame rate */
    gst_caps_set_simple(fixed, "framerate", GST_TYPE_FRACTION, 60, 1, NULL);
    gst_app_src_set_caps(GST_APP_SRC(s->video_src), fixed);
    gst_caps_unref(fixed);
    GstCaps *eld = gst_caps_from_string(eld_caps);
    gst_app_src_set_caps(GST_APP_SRC(s->eld_src), eld);
    gst_caps_unref(eld);

    GstElement *pcm = gst_bin_get_by_name(GST_BIN(s->decode), "p");
    GstAppSinkCallbacks callbacks = { .new_sample = on_pcm };
    gst_app_sink_set_callbacks(GST_APP_SINK(pcm), &callbacks, s, NULL);
    gst_object_unref(pcm);

    if (gst_element_set_state(s->encode, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE ||
        gst_element_set_state(s->decode, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        segment_free(s);
        return NULL;
    }
    write_frame(s, frame, 0);
    s->ticker = g_thread_new("capture-ticker", ticker_thread, s);
    return s;
}

/* Encodes a few black frames to nowhere.  The first use of the encoder in a process takes a second
 * or more, and a recording would show a still picture for that time. */
static gpointer warm_up(gpointer data) {
    char *encoder = find_encoder(0);
    if (!encoder) return NULL;
    gboolean nv12 = g_str_has_prefix(encoder, "mf");
    char *launch = g_strdup_printf(
        "appsrc name=v format=time caps=video/x-raw,format=%s,width=640,height=480,framerate=60/1 "
        "! d3d12upload ! d3d12download ! videoconvert ! %s ! h264parse ! mux. "
        "appsrc name=a format=time caps=audio/x-raw,format=S16LE,layout=interleaved,rate=44100,channels=2 "
        "! audioconvert ! avenc_aac ! aacparse ! mux. "
        "mp4mux name=mux fragment-duration=2000 ! fakesink sync=false", nv12 ? "NV12" : "I420", encoder);
    GstElement *p = gst_parse_launch(launch, NULL);
    g_free(launch);
    g_free(encoder);
    if (!p) return NULL;
    GstElement *video = gst_bin_get_by_name(GST_BIN(p), "v"), *audio = gst_bin_get_by_name(GST_BIN(p), "a");
    if (video && audio && gst_element_set_state(p, GST_STATE_PLAYING) != GST_STATE_CHANGE_FAILURE) {
        const gsize luma = 640 * 480;
        for (int i = 0; i < 6; i++) {
            GstBuffer *b = gst_buffer_new_allocate(NULL, luma * 3 / 2, NULL);
            gst_buffer_memset(b, 0, 16, luma);
            gst_buffer_memset(b, luma, 128, luma / 2);
            GST_BUFFER_PTS(b) = i * GST_SECOND / 60;
            gst_app_src_push_buffer(GST_APP_SRC(video), b);
        }
        GstBuffer *b = gst_buffer_new_allocate(NULL, RATE / 10 * FRAME_BYTES, NULL);
        gst_buffer_memset(b, 0, 0, RATE / 10 * FRAME_BYTES);
        GST_BUFFER_PTS(b) = 0;
        gst_app_src_push_buffer(GST_APP_SRC(audio), b);
        gst_app_src_end_of_stream(GST_APP_SRC(video));
        gst_app_src_end_of_stream(GST_APP_SRC(audio));
        GstBus *bus = gst_element_get_bus(p);
        GstMessage *msg = gst_bus_timed_pop_filtered(bus, 10 * GST_SECOND, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
        if (msg && GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
            GError *error = NULL;
            gst_message_parse_error(msg, &error, NULL);
            g_printerr("capture warm-up: %s\n", error->message);   /* harmless: recording only starts slower */
            g_clear_error(&error);
        }
        if (msg) gst_message_unref(msg);
        gst_object_unref(bus);
    }
    gst_element_set_state(p, GST_STATE_NULL);
    gst_clear_object(&video);
    gst_clear_object(&audio);
    gst_object_unref(p);
    return NULL;
}

/* completes the file; runs in its own thread because it can take a while */
static gpointer segment_finish(gpointer data) {
    segment_t *s = data;
    g_mutex_lock(&s->lock);
    GstClockTime now = now_ns();
    GstClockTime end = MAX(now > s->start ? now - s->start : 0, s->last_video + GST_MSECOND);
    write_frame(s, s->last_frame, end);            /* gives the previous frame its full length */
    fill_silence(s, end);
    s->stopping = TRUE;
    g_mutex_unlock(&s->lock);
    g_thread_join(s->ticker);

    gst_app_src_end_of_stream(GST_APP_SRC(s->video_src));
    gst_app_src_end_of_stream(GST_APP_SRC(s->audio_src));
    GstBus *bus = gst_element_get_bus(s->encode);
    GstMessage *msg = gst_bus_timed_pop_filtered(bus, 15 * GST_SECOND, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
    gst_object_unref(bus);
    gst_element_set_state(s->encode, GST_STATE_NULL);
    if (msg && GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS) {
        emit("recorded", s->path);
    } else if (msg) {
        GError *error = NULL;
        gst_message_parse_error(msg, &error, NULL);
        emit("capture-error", error->message);
        g_clear_error(&error);
    } else {
        emit("capture-error", "timeout");
    }
    if (msg) gst_message_unref(msg);
    segment_free(s);
    g_mutex_lock(&lock);
    unfinished--;
    g_cond_broadcast(&finished);
    g_mutex_unlock(&lock);
    return NULL;
}

/* ---- called with the global lock held ---- */

static void close_segment(void) {
    if (!segment) return;
    unfinished++;
    g_thread_unref(g_thread_new("capture-finish", segment_finish, segment));
    segment = NULL;
}

static void push_eld(GstBuffer *packet) {
    if (GST_BUFFER_PTS(packet) < segment->start) return;
    GstBuffer *b = gst_buffer_copy(packet);
    GST_BUFFER_PTS(b) = GST_BUFFER_PTS(packet) - segment->start;
    gst_app_src_push_buffer(GST_APP_SRC(segment->eld_src), b);
}

static void open_segment(GstCaps *caps, GstBuffer *frame) {
    GstStructure *st = gst_caps_get_structure(caps, 0);
    gst_structure_get_int(st, "width", &caps_width);
    gst_structure_get_int(st, "height", &caps_height);
    part++;
    char *path = part == 1 ? g_strdup_printf("%s.mp4", base_path) : g_strdup_printf("%s (%d).mp4", base_path, part);
    segment = segment_new(path, caps, frame, now_ns());
    if (segment) {
        /* sound arrives before its time, so the first part of this file is already here */
        for (GList *l = recent_audio.head; l; l = l->next) push_eld(l->data);
        emit("recording", path);
    } else {
        g_clear_pointer(&base_path, g_free);
        emit("capture-error", "encoder");
    }
    g_free(path);
}

/* the client's presentation time of a frame, on the local real-time clock */
static GstClockTime frame_time(GstPad *pad, GstBuffer *frame) {
    GstClockTime now = now_ns(), time = now;
    GstEvent *event = gst_pad_get_sticky_event(pad, GST_EVENT_SEGMENT, 0);
    if (event && sink && GST_BUFFER_PTS_IS_VALID(frame)) {
        const GstSegment *seg;
        gst_event_parse_segment(event, &seg);
        GstClockTime running = gst_segment_to_running_time(seg, GST_FORMAT_TIME, GST_BUFFER_PTS(frame));
        if (GST_CLOCK_TIME_IS_VALID(running)) time = gst_element_get_base_time(sink) + running - offset;
    }
    if (event) gst_event_unref(event);
    /* a wrong clock must not make the file hours long */
    return (time > now + 2 * GST_SECOND || time + 2 * GST_SECOND < now) ? now : time;
}

/* reports what the client really sends: "stats|width|height|frames per second", 0 = not known yet */
static void count_frame(GstPad *pad) {
    int width = 0, height = 0;
    GstCaps *caps = gst_pad_get_current_caps(pad);
    if (!caps) return;
    gst_structure_get_int(gst_caps_get_structure(caps, 0), "width", &width);
    gst_structure_get_int(gst_caps_get_structure(caps, 0), "height", &height);
    gst_caps_unref(caps);
    gint64 now = g_get_monotonic_time(), elapsed = now - shown_since;
    gboolean resized = width != shown_width || height != shown_height;
    shown_frames++;
    if (!resized && elapsed < G_TIME_SPAN_SECOND) return;
    /* after a pause the average means nothing: the client sends no frames while its screen is still */
    if (resized || elapsed < G_TIME_SPAN_SECOND * 3 / 2) {
        char text[64];
        g_snprintf(text, sizeof(text), "%d|%d|%d", width, height,
                   resized ? 0 : (int) ((shown_frames * G_TIME_SPAN_SECOND + elapsed / 2) / elapsed));
        emit("stats", text);
    }
    shown_width = width;
    shown_height = height;
    shown_frames = 0;
    shown_since = now;
}

static GstPadProbeReturn on_video(GstPad *pad, GstPadProbeInfo *info, gpointer data) {
    g_mutex_lock(&lock);
    count_frame(pad);
    if (base_path) {
        GstBuffer *frame = GST_PAD_PROBE_INFO_BUFFER(info);
        GstCaps *caps = gst_pad_get_current_caps(pad);
        int width = 0, height = 0;
        if (caps) {
            GstStructure *st = gst_caps_get_structure(caps, 0);
            gst_structure_get_int(st, "width", &width);
            gst_structure_get_int(st, "height", &height);
            if (segment && (width != caps_width || height != caps_height)) close_segment();   /* rotated */
            if (!segment) {
                open_segment(caps, frame);
            } else {
                GstClockTime time = frame_time(pad, frame);
                g_mutex_lock(&segment->lock);
                if (time > segment->start) write_frame(segment, frame, time - segment->start);
                g_mutex_unlock(&segment->lock);
            }
            gst_caps_unref(caps);
        }
    }
    g_mutex_unlock(&lock);
    return GST_PAD_PROBE_OK;
}

/* ---- interface ---- */

void capture_init(capture_event_cb callback, int64_t offset_ns) {
    notify = callback;
    offset = offset_ns;
    g_thread_unref(g_thread_new("capture-warm-up", warm_up, NULL));
}

void capture_attach(GstElement *videosink) {
    if (!notify) return;
    g_mutex_lock(&lock);
    gboolean same = (sink == videosink);
    g_mutex_unlock(&lock);
    if (same) return;
    capture_detach();
    g_mutex_lock(&lock);
    shown_width = shown_height = 0;
    sink = gst_object_ref(videosink);
    sink_pad = gst_element_get_static_pad(videosink, "sink");
    probe_id = gst_pad_add_probe(sink_pad, GST_PAD_PROBE_TYPE_BUFFER, on_video, NULL, NULL);
    g_mutex_unlock(&lock);
}

void capture_detach(void) {
    capture_stop();
    g_mutex_lock(&lock);
    GstPad *pad = sink_pad;
    GstElement *old = sink;
    gulong id = probe_id;
    sink = NULL;
    sink_pad = NULL;
    probe_id = 0;
    g_mutex_unlock(&lock);
    if (pad) {
        gst_pad_remove_probe(pad, id);
        gst_object_unref(pad);
        gst_object_unref(old);
    }
}

void capture_push_audio(const unsigned char *data, int len, uint64_t time_ns) {
    g_mutex_lock(&lock);
    GstClockTime now = now_ns();
    if (notify && len > 0 && time_ns < now + 2 * GST_SECOND) {
        GstBuffer *b = gst_buffer_new_allocate(NULL, len, NULL);
        gst_buffer_fill(b, 0, data, len);
        GST_BUFFER_PTS(b) = time_ns;
        if (segment) push_eld(b);
        g_queue_push_tail(&recent_audio, b);
        while (!g_queue_is_empty(&recent_audio)) {
            GstBuffer *oldest = g_queue_peek_head(&recent_audio);
            if (GST_BUFFER_PTS(oldest) + GST_SECOND > now && g_queue_get_length(&recent_audio) < 400) break;
            gst_buffer_unref(g_queue_pop_head(&recent_audio));
        }
    }
    g_mutex_unlock(&lock);
}

static GstSample *last_sample(void) {
    GstSample *sample = NULL;
    g_mutex_lock(&lock);
    GstElement *element = sink ? gst_object_ref(sink) : NULL;
    g_mutex_unlock(&lock);
    if (element) {
        g_object_get(element, "last-sample", &sample, NULL);
        gst_object_unref(element);
    }
    return sample;
}

void capture_snapshot(const char *path) {
    GstSample *sample = last_sample();
    if (!sample) {
        emit("capture-error", "no picture");
        return;
    }
    GError *error = NULL;
    GstElement *p = gst_parse_launch("appsrc name=v format=time ! d3d12download ! videoconvert ! video/x-raw,format=RGB "
                                     "! pngenc ! filesink name=f", &error);
    if (p) {
        GstElement *src = gst_bin_get_by_name(GST_BIN(p), "v"), *file = gst_bin_get_by_name(GST_BIN(p), "f");
        g_object_set(file, "location", path, NULL);
        gst_app_src_set_caps(GST_APP_SRC(src), gst_sample_get_caps(sample));
        gst_element_set_state(p, GST_STATE_PLAYING);
        GstBuffer *b = gst_buffer_copy(gst_sample_get_buffer(sample));
        GST_BUFFER_PTS(b) = 0;
        gst_app_src_push_buffer(GST_APP_SRC(src), b);
        gst_app_src_end_of_stream(GST_APP_SRC(src));
        GstBus *bus = gst_element_get_bus(p);
        GstMessage *msg = gst_bus_timed_pop_filtered(bus, 5 * GST_SECOND, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
        if (msg && GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) gst_message_parse_error(msg, &error, NULL);
        gst_element_set_state(p, GST_STATE_NULL);
        if (msg && !error) {
            emit("snapshot", path);
        } else {
            emit("capture-error", error ? error->message : "timeout");
        }
        if (msg) gst_message_unref(msg);
        gst_object_unref(bus);
        gst_object_unref(src);
        gst_object_unref(file);
        gst_object_unref(p);
    } else {
        emit("capture-error", error->message);
    }
    g_clear_error(&error);
    gst_sample_unref(sample);
}

void capture_start(const char *base) {
    GstSample *sample = last_sample();             /* a still screen sends no new frame */
    if (!sample) {
        emit("capture-error", "no picture");
        return;
    }
    g_mutex_lock(&lock);
    if (!base_path) {
        base_path = g_strdup(base);
        part = 0;
        open_segment(gst_sample_get_caps(sample), gst_sample_get_buffer(sample));
    }
    g_mutex_unlock(&lock);
    gst_sample_unref(sample);
}

void capture_stop(void) {
    g_mutex_lock(&lock);
    close_segment();
    g_clear_pointer(&base_path, g_free);
    g_mutex_unlock(&lock);
}

void capture_wait(void) {
    gint64 deadline = g_get_monotonic_time() + 20 * G_TIME_SPAN_SECOND;
    g_mutex_lock(&lock);
    while (unfinished && g_cond_wait_until(&finished, &lock, deadline)) { }
    g_mutex_unlock(&lock);
}
