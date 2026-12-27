// MPEG-2 video (ISO/IEC 13818-2, main profile, 4:2:0), written from the standard. Windows has a decoder of its own, but refuses it without a licence (C004F011).
#pragma once
#include <cstdint>
#include <memory>
#include <vector>
namespace tmx::mpeg2 {
struct Info {                                                         // what a game may ask about a picture
    uint16_t width = 0, height = 0, time_reference = 0, vbv_delay = 0; uint8_t aspect = 0, rate = 0, video_format = 5, primaries = 2, transfer = 2, matrix = 2, type = 0 /* 1 I, 2 P, 3 B */, structure = 3; uint8_t second_type = 0; uint16_t second_vbv_delay = 0;      // second_: of the second field, when the picture came as two; type 0: it did not
    bool progressive_sequence = false, low_delay = false, colours = false, top_first = false, repeat_first = false, progressive = false, closed = false, broken = false; uint32_t time_code = 0;
};
struct Frame { std::vector<uint8_t> plane[3]; uint32_t stride[3]{}, lines[3]{}; Info info; int64_t tag = 0; };      // whole macroblocks; info.width x info.height of them are to be seen
class Decoder {
public:
    Decoder(); ~Decoder();
    // One access unit (or several). Pictures come out in the order in which they are shown. false: something in it is damaged; what could be decoded still comes
    bool feed(const uint8_t* data, size_t size, int64_t tag, std::vector<std::shared_ptr<Frame>>& out);
    void drain(std::vector<std::shared_ptr<Frame>>& out);              // the end of the stream: what was held back
    void reset();
private:
    struct Inner; std::unique_ptr<Inner> in;
};
}
