// Added in 2026 by willailora: the codec's decoders that come in a file of their own.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "gguf.h"

namespace irodori {

/** The decoders any v5 model can use from a file of their own: Aratako's fast-24k and DeNA's four distilled ones. */
const std::vector<std::string> & separate_decoders();

/** One of DeNA's distilled decoders in the file `pull` made: its layers are the codec's own with fewer channels. */
struct DistilledFile {
    std::shared_ptr<const Gguf> file;
    int hop = 0, sample_rate = 0;
    std::vector<int64_t> rates;
};

/** The upsampling rates of a distilled decoder at 48000 or 24000 Hz, which multiply to its samples a latent frame. */
std::vector<int64_t> distilled_rates(int sample_rate);

inline constexpr char kDistilledArchitecture[] = "irodori-codec-decoder";

DistilledFile open_distilled(const std::string & path, const std::string & name);

}  // namespace irodori
