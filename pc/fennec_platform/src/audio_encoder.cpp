#include "audio_encoder.h"

#include <cstdio>
#include <iterator>
#include <string>

namespace fennec::platform::detail {

void check(HRESULT hr, const char* what) {
    if (FAILED(hr)) {
        char buffer[160];
        std::snprintf(buffer, sizeof(buffer), "%s failed hr=0x%08lX", what,
                      static_cast<unsigned long>(hr));
        throw AudioError(buffer);
    }
}

QByteArray build_asc(int sample_rate, int channels) {
    static constexpr int kRates[] = {96000, 88200, 64000, 48000, 44100, 32000, 24000,
                                     22050, 16000, 12000, 11025, 8000,  7350};
    int index = -1;
    for (int i = 0; i < static_cast<int>(std::size(kRates)); ++i) {
        if (kRates[i] == sample_rate) {
            index = i;
            break;
        }
    }
    if (index < 0) throw AudioError("sample rate not in AAC frequency table");
    if (channels < 1 || channels > 2) throw AudioError("unsupported channel count");
    const auto asc = (2 << 11) | (index << 7) | (channels << 3);
    QByteArray out(2, '\0');
    out[0] = static_cast<char>((asc >> 8) & 0xFF);
    out[1] = static_cast<char>(asc & 0xFF);
    return out;
}

}  // namespace fennec::platform::detail
