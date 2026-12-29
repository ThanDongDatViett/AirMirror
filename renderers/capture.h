/* AirMirror addition to UxPlay (GPLv3 or later): screenshots and recording of the mirrored screen. */
#ifndef CAPTURE_H
#define CAPTURE_H

#include <gst/gst.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* events: "snapshot" path, "recording" path, "recorded" path, "capture-error" reason */
typedef void (*capture_event_cb)(const char *event, const char *arg);

/* offset_ns: how much later than the client's presentation time the video is shown */
void capture_init(capture_event_cb callback, int64_t offset_ns);

/* called by the video renderer when a video sink starts and before it stops */
void capture_attach(GstElement *videosink);
void capture_detach(void);

/* one AAC-ELD frame and its presentation time on the local real-time clock */
void capture_push_audio(const unsigned char *data, int len, uint64_t time_ns);

void capture_snapshot(const char *path);           /* writes a PNG file */
/* writes <base>.mp4; when the phone is rotated, continues in <base> (2).mp4 and so on */
void capture_start(const char *base);
void capture_stop(void);
/* waits until files of stopped recordings are complete */
void capture_wait(void);

#ifdef __cplusplus
}
#endif
#endif
