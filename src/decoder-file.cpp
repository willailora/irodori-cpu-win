// Added in 2026 by willailora: the codec's decoders that come in a file of their own.
#include "decoder-file.h"

#include <stdexcept>

#include "fast-decoder.h"

namespace irodori {

const std::vector<std::string> & separate_decoders() {
    static const std::vector<std::string> names = {kFastDecoder, "w768-24k", "w384-24k", "w768-48k", "w384-48k"};
    return names;
}

std::vector<int64_t> distilled_rates(int sample_rate) { return {12, 10, sample_rate == 24000 ? 4 : 8, 2}; }

DistilledFile open_distilled(const std::string & path, const std::string & name) {
    DistilledFile d;
    d.file = std::make_shared<const Gguf>(path);
    d.sample_rate = (int) d.file->u64("speech.sample_rate");
    if (d.file->str("general.architecture") != kDistilledArchitecture || d.file->str("general.name") != name ||
        (d.sample_rate != 24000 && d.sample_rate != 48000)) {
        throw std::runtime_error(path + " is not the codec decoder " + name);
    }
    d.hop = d.sample_rate / 25;
    d.rates = distilled_rates(d.sample_rate);
    return d;
}

}  // namespace irodori
