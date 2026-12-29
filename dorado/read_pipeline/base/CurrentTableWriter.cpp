#include "read_pipeline/base/CurrentTableWriter.h"

#include "read_pipeline/base/messages/SimplexRead.h"
#include "utils/sequence_utils.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace dorado {

static_assert(std::endian::native == std::endian::little && sizeof(float) == 4);

CurrentTableWriter::CurrentTableWriter(const std::filesystem::path& prefix)
        : m_samples_path(prefix.string() + ".samples.bin"),
          m_index_path(prefix.string() + ".reads.bin") {
    const auto name = prefix.filename();
    if (prefix.empty() || name.empty() || name == "." || name == "..") {
        throw std::runtime_error("Current export prefix must end with a file name: " +
                                 prefix.string());
    }
    const auto parent = prefix.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }
    m_samples_file = std::fopen(m_samples_path.c_str(), "wbx");
    if (!m_samples_file) {
        throw std::runtime_error("Cannot create new current table: " + m_samples_path);
    }
    m_index_file = std::fopen(m_index_path.c_str(), "wbx");
    if (!m_index_file) {
        std::fclose(m_samples_file);
        std::remove(m_samples_path.c_str());
        throw std::runtime_error("Cannot create new read index: " + m_index_path);
    }
}

CurrentTableWriter::~CurrentTableWriter() {
    if (m_samples_file) {
        std::fclose(m_samples_file);
    }
    if (m_index_file) {
        std::fclose(m_index_file);
    }
    if (!m_finished) {
        std::remove(m_index_path.c_str());
        std::remove(m_samples_path.c_str());
    }
}

void CurrentTableWriter::write_read(const SimplexRead& read) {
    const auto& common = read.read_common;
    const auto& moves = common.moves;
    const auto& seq = common.seq;
    const int stride = common.attributes.model_stride;
    // split_point locates the subread in the parent signal. Trimming advances the start
    // within that subread. Both offsets count samples, not bytes or model steps.
    const uint64_t first_sample = common.split_point + common.num_trimmed_samples;
    const uint64_t sample_count = common.get_raw_data_samples();
    const uint64_t parent_sample_count = common.original_adc_samples.numel();

    // Errors are reported from finish() on the caller's thread rather than thrown from a worker.
    if (sample_count > std::numeric_limits<uint32_t>::max()) {
        record_error("Sample count exceeds the 32-bit index limit for read " + common.read_id);
        return;
    }
    if (first_sample > parent_sample_count || sample_count > parent_sample_count - first_sample ||
        moves.size() != sample_count / stride ||
        std::count(moves.begin(), moves.end(), 1) != static_cast<ptrdiff_t>(seq.size())) {
        record_error("Invalid signal or move table for read " + common.read_id);
        return;
    }

    // UUID text starts with the high word. The little-endian index stores the low word first.
    const auto parse_uuid = [](const std::string& text, uint64_t& low, uint64_t& high) {
        std::array<char, 32> hex{};
        if (text.size() == 32) {
            std::copy_n(text.data(), 32, hex.data());
        } else if (text.size() == 36 && text[8] == '-' && text[13] == '-' && text[18] == '-' &&
                   text[23] == '-') {
            std::copy_n(text.data(), 8, hex.data());
            std::copy_n(text.data() + 9, 4, hex.data() + 8);
            std::copy_n(text.data() + 14, 4, hex.data() + 12);
            std::copy_n(text.data() + 19, 4, hex.data() + 16);
            std::copy_n(text.data() + 24, 12, hex.data() + 20);
        } else {
            return false;
        }
        const auto* digits = hex.data();
        return std::from_chars(digits, digits + 16, high, 16).ptr == digits + 16 &&
               std::from_chars(digits + 16, digits + 32, low, 16).ptr == digits + 32;
    };
    IndexEntry entry{};
    if (!parse_uuid(common.read_id, entry.read_id_low, entry.read_id_high)) {
        record_error("Invalid read UUID for current export: " + common.read_id);
        return;
    }
    const auto& pod5_read_id =
            common.parent_read_id.empty() ? common.read_id : common.parent_read_id;
    if (!parse_uuid(pod5_read_id, entry.pod5_read_id_low, entry.pod5_read_id_high)) {
        record_error("Invalid POD5 read UUID for current export: " + pod5_read_id);
        return;
    }
    entry.pod5_sample_offset = first_sample;

    std::vector<uint8_t> packed_codes((3 * sample_count + 7) / 8);
    size_t bases_started = 0;
    for (size_t step = 0; step < moves.size(); ++step) {
        if (moves[step] > 1) {
            record_error("Multiple bases in one model step for read " + common.read_id);
            return;
        }
        // Leading samples use the first base. RNA moves follow the signal, so walk
        // the reported RNA sequence backwards without reversing the samples.
        bases_started += moves[step];
        const size_t base_index = bases_started == 0 ? 0 : bases_started - 1;
        const char base = seq[common.is_rna_model ? seq.size() - 1 - base_index : base_index];
        const int base_code = utils::base_to_int(base);  // Maps U to 3, like T.

        // Stitching drops the move for an incomplete final stride. Its samples still
        // belong to the last base. Only the first sample of a move sets bit 2.
        const size_t step_start = step * stride;
        const size_t step_end = step + 1 == moves.size() ? sample_count : step_start + stride;
        for (size_t i = step_start; i < step_end; ++i) {
            const int sample_code = base_code | ((i == step_start && moves[step]) ? 4 : 0);
            const size_t byte_index = (3 * i) / 8;
            const size_t bit_offset = (3 * i) % 8;
            packed_codes[byte_index] |= static_cast<uint8_t>(sample_code << bit_offset);
            // A code starting at bit 6 or 7 spans two bytes.
            if (bit_offset > 5) {
                packed_codes[byte_index + 1] =
                        static_cast<uint8_t>(sample_code >> (8 - bit_offset));
            }
        }
    }

    entry.sample_count = static_cast<uint32_t>(sample_count);
    entry.shift = common.shift;
    entry.scale = common.scale;
    entry.calibration_offset = read.offset;
    entry.calibration_scale = read.scaling;
    common.scaling_method.copy(entry.scaling_method, sizeof(entry.scaling_method));

    const auto* adc = common.original_adc_samples.data_ptr<int16_t>() + first_sample;
    {
        // Keep each signal block and its index entry together.
        std::lock_guard lock(m_mutex);
        if (!m_write_error.empty()) {
            return;
        }
        if (std::fwrite(adc, sizeof(*adc), sample_count, m_samples_file) == sample_count &&
            std::fwrite(packed_codes.data(), 1, packed_codes.size(), m_samples_file) ==
                    packed_codes.size()) {
            entry.byte_offset = m_next_byte_offset;
            m_index.push_back(entry);
            m_next_byte_offset += sample_count * sizeof(*adc) + packed_codes.size();
            return;
        }
    }
    record_error("Cannot write current samples for read " + common.read_id);
}

void CurrentTableWriter::record_error(std::string message) {
    std::lock_guard lock(m_mutex);
    if (m_write_error.empty()) {
        spdlog::error("{}. The current export will fail when basecalling finishes.", message);
        m_write_error = std::move(message);
    }
}

void CurrentTableWriter::finish() {
    if (!m_write_error.empty()) {
        throw std::runtime_error(m_write_error);
    }
    if (std::fclose(std::exchange(m_samples_file, nullptr)) != 0) {
        throw std::runtime_error("Cannot finish writing current samples: " + m_samples_path);
    }

    const auto uuid = [](const IndexEntry& entry) {
        return std::tie(entry.read_id_high, entry.read_id_low);
    };
    std::ranges::sort(m_index, {}, uuid);
    const auto duplicate = std::ranges::adjacent_find(m_index, {}, uuid);
    if (duplicate != m_index.end()) {
        throw std::runtime_error(
                fmt::format("Duplicate read UUID in current export: {:016x}{:016x}",
                            duplicate->read_id_high, duplicate->read_id_low));
    }
    // Serialise fields explicitly so alignment padding never enters the 76-byte disk record.
    constexpr size_t record_size = 16 + 8 + 4 + 4 * sizeof(float) +
                                   sizeof(IndexEntry::scaling_method) + 8 + 16;
    static_assert(record_size == 76);
    std::array<std::byte, record_size> record{};
    const auto put = [&record](size_t& offset, const auto& value) {
        std::memcpy(record.data() + offset, &value, sizeof(value));
        offset += sizeof(value);
    };
    for (const auto& entry : m_index) {
        size_t offset = 0;
        put(offset, entry.read_id_low);
        put(offset, entry.read_id_high);
        put(offset, entry.byte_offset);
        put(offset, entry.sample_count);
        put(offset, entry.shift);
        put(offset, entry.scale);
        put(offset, entry.calibration_offset);
        put(offset, entry.calibration_scale);
        put(offset, entry.scaling_method);
        put(offset, entry.pod5_sample_offset);
        put(offset, entry.pod5_read_id_low);
        put(offset, entry.pod5_read_id_high);
        if (std::fwrite(record.data(), record.size(), 1, m_index_file) != 1) {
            throw std::runtime_error("Cannot write read index: " + m_index_path);
        }
    }
    if (std::fclose(std::exchange(m_index_file, nullptr)) != 0) {
        throw std::runtime_error("Cannot finish writing read index: " + m_index_path);
    }
    m_finished = true;
}

}  // namespace dorado
