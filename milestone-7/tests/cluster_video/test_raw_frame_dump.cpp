// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The raw picture on request (raw_frame_dump.hpp): 800x480 unscaled, once per request, and no effect on the map.
#define AA_RAW_FRAME_REQUEST "raw-frame-test.request"
#define AA_RAW_FRAME_PNG "raw-frame-test.png"
#include "hardware_peer.hpp"

static const uint8_t access_unit[]={0,0,0,1,0x67,1,2,0,0,1,0x68,3,4,0,0,0,1,0x65,5,6};

// The second pixmap, made only for a dump. The first stays with HardwarePeer, which insists on 522x313.
struct RawPeer : HardwarePeer {
    enum Fail { None, Create, Allocate, Geometry, Read };
    Fail fail;
    void *first, *raw;
    std::vector<uint8_t> raw_pixels;
    int raw_size[2], raw_stride;
    unsigned dumps;
    RawPeer() : fail(None), first(0), raw(0), raw_stride(800 * 4 + 32), dumps(0) { raw_size[0] = raw_size[1] = 0; }
    static void* raw_buffer() { return (void*)12; }
    int screen_create_pixmap(void** out, void* context) {
        if (first && fail == Create) return -1;
        const int rc = HardwarePeer::screen_create_pixmap(out, context);
        if (!first) first = *out; else raw = *out;
        return rc;
    }
    int screen_destroy_pixmap(void* p) { if (p == raw) raw = 0; return HardwarePeer::screen_destroy_pixmap(p); }
    int screen_set_pixmap_property_iv(void* p, int property, const int* value) {
        if (p != raw) return HardwarePeer::screen_set_pixmap_property_iv(p, property, value);
        if (property == aa_cluster::hardware::BufferSize) { raw_size[0] = value[0]; raw_size[1] = value[1]; }
        if (property == aa_cluster::hardware::Usage) assert(*value == 14);
        return 0;
    }
    int screen_create_pixmap_buffer(void* p) {
        if (p != raw) return HardwarePeer::screen_create_pixmap_buffer(p);
        if (fail == Allocate) return -1;
        assert(raw_size[0] == 800 && raw_size[1] == 480);
        raw_pixels.assign(raw_stride * 480, 0xe7);
        return 0;
    }
    int screen_get_pixmap_property_pv(void* p, int property, void** out) {
        if (p != raw) return HardwarePeer::screen_get_pixmap_property_pv(p, property, out);
        *out = raw_buffer(); return 0;
    }
    int screen_get_buffer_property_pv(void* b, int property, void** out) {
        if (b != raw_buffer()) return HardwarePeer::screen_get_buffer_property_pv(b, property, out);
        *out = &raw_pixels[0]; return 0;
    }
    int screen_get_buffer_property_iv(void* b, int property, int* out) {
        if (b != raw_buffer()) return HardwarePeer::screen_get_buffer_property_iv(b, property, out);
        if (property == aa_cluster::hardware::Stride) *out = raw_stride;
        else if (property == aa_cluster::hardware::Format) *out = 8;
        else { out[0] = fail == Geometry ? 896 : 800; out[1] = 480; }
        return 0;
    }
    int read_picture(void* window, void* buffer) {
        if (buffer != raw_buffer()) return HardwarePeer::read_picture(window, buffer);
        assert(window == child);
        ++dumps;
        if (fail == Read) return -1;
        for (int y = 0; y < 480; ++y) for (int x = 0; x < 800; ++x) {
            uint8_t* p = &raw_pixels[y * raw_stride + x * 4];
            p[0] = x % 256; p[1] = y % 256; p[2] = x / 256 + 7; p[3] = 0;
        }
        return 0;
    }
};

static void request() { FILE* f = fopen(AA_RAW_FRAME_REQUEST, "w"); assert(f); fclose(f); }
static bool exists(const char* path) { return access(path, F_OK) == 0; }

static std::vector<uint8_t> file_bytes() {
    std::vector<uint8_t> bytes;
    FILE* f = fopen(AA_RAW_FRAME_PNG, "rb"); assert(f);
    for (int c; (c = fgetc(f)) != EOF;) bytes.push_back(uint8_t(c));
    fclose(f);
    return bytes;
}

// The PNG's pixel rows: its IDAT is zlib "stored" blocks (screenshot_png.hpp).
static std::vector<uint8_t> png_rows(const std::vector<uint8_t>& png) {
    assert(png.size() == nbt::png::fileSize(800, 480) && png[0] == 0x89 && png[1] == 'P');
    assert(png[18] == 3 && png[19] == 32 && png[22] == 1 && png[23] == 224);   // IHDR 800x480
    std::vector<uint8_t> rows;
    size_t at = 8 + 25 + 8 + 2;
    for (bool last = false; !last;) {
        last = png[at] == 1;
        const unsigned n = png[at + 1] | png[at + 2] << 8;
        rows.insert(rows.end(), png.begin() + at + 5, png.begin() + at + 5 + n);
        at += 5 + n;
    }
    return rows;
}

int main() {
    typedef HardwarePeer::P P;
    unlink(AA_RAW_FRAME_REQUEST); unlink(AA_RAW_FRAME_PNG);
    std::vector<uint8_t> output(P::ContentWidth * P::ContentHeight * 4), reference;
    for (int mode = RawPeer::None; mode <= RawPeer::Read; ++mode) {
        RawPeer peer; peer.fail = RawPeer::Fail(mode);
        aa_cluster::hardware::Session<RawPeer> decoder(peer);
        assert(decoder.open());
        assert(decoder.decode(access_unit, sizeof(access_unit), 0, &output[0], true) == 0);
        // Without a request: no second pixmap, no file.
        peer.clock += 100000; assert(decoder.poll(&output[0]) == 1);
        assert(!peer.dumps && !exists(AA_RAW_FRAME_PNG));
        reference = output;
        const size_t objects = peer.objects.size();
        // The phone is quiet: the dump still happens, and the same map stays valid.
        request();
        peer.clock += 1100000; assert(decoder.poll(&output[0]) == 0);
        assert(!exists(AA_RAW_FRAME_REQUEST) && peer.objects.size() == objects);
        assert(exists(AA_RAW_FRAME_PNG) == (mode == RawPeer::None));
        if (mode == RawPeer::None) {
            assert(peer.dumps == 1);
            const std::vector<uint8_t> rows = png_rows(file_bytes());
            assert(rows.size() == 480u * 2401u);
            for (unsigned y = 0; y < 480; ++y) for (unsigned x = 0; x < 800; ++x) {
                const uint8_t* p = &rows[y * 2401 + 1 + x * 3];
                assert(p[0] == x / 256 + 7 && p[1] == y % 256 && p[2] == x % 256);
            }
            peer.clock += 1100000; assert(decoder.poll(&output[0]) == 0 && peer.dumps == 1);   // once per request
        }
        // The next map picture arrives as before, whatever happened to the dump.
        assert(decoder.decode(access_unit, sizeof(access_unit), 0, &output[0], true) == 0);
        peer.clock += 100000; assert(decoder.poll(&output[0]) == 1);
        assert(output[P::PaddingX * 4 + 2] == reference[P::PaddingX * 4 + 2] + 1);
        decoder.close(); assert(peer.objects.empty());
        unlink(AA_RAW_FRAME_PNG);
    }
    puts("PASS raw 800x480 picture on request: exact pixels, once per request, failures leave the map alone");
}
