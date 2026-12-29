/*
 * AirMirror addition to UxPlay (GPLv3 or later).
 *
 * iOS sends H.264 with only I/P frames in display order, but its SPS does not say so
 * (no VUI bitstream_restriction).  Decoders must then assume frames could be reordered and
 * hold back a full decoded-picture-buffer (up to 9 frames) before showing anything.
 * This rewrites the SPS to declare max_num_reorder_frames = 0.
 */
#ifndef H264_LOWDELAY_H
#define H264_LOWDELAY_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace h264_lowdelay {

struct BitReader {
    const std::vector<uint8_t> &b;
    size_t pos = 0;
    bool ok = true;
    explicit BitReader(const std::vector<uint8_t> &v) : b(v) {}
    uint32_t u(int n) {
        uint32_t v = 0;
        while (n-- > 0) {
            if ((pos >> 3) >= b.size()) { ok = false; return 0; }
            v = (v << 1) | ((b[pos >> 3] >> (7 - (pos & 7))) & 1);
            pos++;
        }
        return v;
    }
    uint32_t ue() {
        int zeros = 0;
        while (ok && !u(1)) {
            if (++zeros > 31) { ok = false; return 0; }
        }
        return ok ? ((1u << zeros) - 1 + u(zeros)) : 0;
    }
};

struct BitWriter {
    std::vector<uint8_t> b;
    int used = 8;
    void u(uint32_t v, int n) {
        while (n-- > 0) {
            if (used == 8) { b.push_back(0); used = 0; }
            b.back() |= ((v >> n) & 1) << (7 - used++);
        }
    }
    void ue(uint32_t v) {
        int len = 0;
        for (uint32_t t = v + 1; t > 1; t >>= 1) len++;
        u(0, len);
        u(v + 1, len + 1);
    }
};

inline void skip_scaling_list(BitReader &r, int size) {
    int last = 8, next = 8;
    for (int i = 0; i < size && r.ok; i++) {
        if (next) {
            uint32_t k = r.ue();
            int delta = (k & 1) ? (int) ((k + 1) / 2) : -(int) (k / 2);
            next = (last + delta + 256) % 256;
        }
        last = next ? next : last;
    }
}

inline void skip_hrd(BitReader &r) {
    uint32_t cpb_cnt = r.ue() + 1;
    if (cpb_cnt > 32) { r.ok = false; return; }
    r.u(8);
    for (uint32_t i = 0; i < cpb_cnt && r.ok; i++) { r.ue(); r.ue(); r.u(1); }
    r.u(20);
}

/* nal: SPS NAL without start code.  Returns false (out untouched) if it cannot be parsed. */
inline bool rewrite_sps(const uint8_t *nal, size_t len, std::vector<uint8_t> &out) {
    if (len < 5 || (nal[0] & 0x1f) != 7) return false;
    std::vector<uint8_t> rbsp;
    for (size_t i = 1, zeros = 0; i < len; i++) {
        if (zeros >= 2 && nal[i] == 3) { zeros = 0; continue; }
        zeros = nal[i] ? 0 : zeros + 1;
        rbsp.push_back(nal[i]);
    }

    BitReader r(rbsp);
    uint32_t profile = r.u(8);
    r.u(16);                                          /* constraint flags, level */
    r.ue();                                           /* sps id */
    switch (profile) {
    case 100: case 110: case 122: case 244: case 44: case 83:
    case 86: case 118: case 128: case 138: case 139: case 134: case 135: {
        uint32_t chroma = r.ue();
        if (chroma == 3) r.u(1);
        r.ue(); r.ue(); r.u(1);
        if (r.u(1)) {
            for (int i = 0; i < (chroma == 3 ? 12 : 8); i++) {
                if (r.u(1)) skip_scaling_list(r, i < 6 ? 16 : 64);
            }
        }
        break;
    }
    default:
        break;
    }
    r.ue();                                           /* log2_max_frame_num */
    uint32_t poc_type = r.ue();
    if (poc_type == 0) {
        r.ue();
    } else if (poc_type == 1) {
        r.u(1); r.ue(); r.ue();
        uint32_t n = r.ue();
        if (n > 255) return false;
        while (n--) r.ue();
    }
    uint32_t num_ref_frames = r.ue();
    r.u(1);
    r.ue(); r.ue();                                   /* width, height */
    if (!r.u(1)) r.u(1);                              /* frame_mbs_only, mbaff */
    r.u(1);
    if (r.u(1)) { r.ue(); r.ue(); r.ue(); r.ue(); }   /* cropping */
    if (!r.ok || num_ref_frames > 16) return false;

    size_t vui_flag_pos = r.pos;
    bool vui = r.u(1);
    size_t keep = vui_flag_pos;                       /* bits copied unchanged */
    if (vui) {
        if (r.u(1) && r.u(8) == 255) r.u(32);         /* aspect ratio */
        if (r.u(1)) r.u(1);                           /* overscan */
        if (r.u(1)) { r.u(4); if (r.u(1)) r.u(24); }  /* video signal type, colour */
        if (r.u(1)) { r.ue(); r.ue(); }               /* chroma location */
        if (r.u(1)) { r.u(32); r.u(32); r.u(1); }     /* timing */
        bool nal_hrd = r.u(1);
        if (nal_hrd) skip_hrd(r);
        bool vcl_hrd = r.u(1);
        if (vcl_hrd) skip_hrd(r);
        if (nal_hrd || vcl_hrd) r.u(1);
        r.u(1);                                       /* pic_struct_present */
        keep = r.pos;
        r.u(1);                                       /* bitstream_restriction_flag must exist */
    }
    if (!r.ok) return false;

    BitWriter w;
    BitReader c(rbsp);
    while (c.pos < keep) w.u(c.u(1), 1);
    if (!vui) {
        w.u(1, 1);                                    /* vui present */
        w.u(0, 8);                                    /* aspect .. pic_struct: all absent */
    }
    w.u(1, 1);                                        /* bitstream_restriction_flag */
    w.u(1, 1);                                        /* motion_vectors_over_pic_boundaries */
    w.ue(0); w.ue(0);                                 /* max bytes/bits per pic/mb: no limit */
    w.ue(16); w.ue(16);                               /* log2 max mv length */
    w.ue(0);                                          /* max_num_reorder_frames */
    w.ue(num_ref_frames ? num_ref_frames : 1);        /* max_dec_frame_buffering */
    w.u(1, 1);                                        /* stop bit */

    out.clear();
    out.push_back(nal[0]);
    size_t zeros = 0;
    for (uint8_t v : w.b) {
        if (zeros >= 2 && v <= 3) { out.push_back(3); zeros = 0; }
        zeros = v ? 0 : zeros + 1;
        out.push_back(v);
    }
    return true;
}

/* data: access unit with 4-byte start codes, as UxPlay delivers it.  If it starts with an SPS,
 * puts a copy with a rewritten SPS into out and returns true. */
inline bool rewrite_access_unit(const uint8_t *data, size_t len, std::vector<uint8_t> &out) {
    static const uint8_t sc[4] = { 0, 0, 0, 1 };
    if (len < 9 || data[0] || data[1] || data[2] || data[3] != 1 || (data[4] & 0x1f) != 7) return false;
    size_t end = 5;
    while (end + 4 <= len && !(!data[end] && !data[end + 1] && !data[end + 2] && data[end + 3] == 1)) end++;
    if (end + 4 > len) return false;
    std::vector<uint8_t> sps;
    if (!rewrite_sps(data + 4, end - 4, sps)) return false;
    out.assign(sc, sc + 4);
    out.insert(out.end(), sps.begin(), sps.end());
    out.insert(out.end(), data + end, data + len);
    return true;
}

}
#endif
