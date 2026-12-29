#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace dorado {

class SimplexRead;

// Writes the two binary files produced by basecaller --emit-current. Signal blocks
// appear in the order reads finish. Only the in-memory read index is sorted, by numeric UUID.
class CurrentTableWriter {
public:
    // Create PREFIX.samples.bin and PREFIX.reads.bin, creating parent directories if
    // needed. Neither file may already exist.
    // Destruction removes both files unless finish() succeeded.
    explicit CurrentTableWriter(const std::filesystem::path& prefix);
    ~CurrentTableWriter();

    // Append one retained read after splitting and trimming. The read must have
    // original_adc_samples set. Multiple pipeline workers may call this concurrently.
    // The first error is logged straight away and then thrown by finish().
    void write_read(const SimplexRead& read);

    // Call once after all workers have stopped. Writes the sorted index, closes both
    // files and throws std::runtime_error on validation or I/O errors from either stage.
    void finish();

private:
    // Serialised into the 76-byte little-endian record documented in the README.
    struct IndexEntry {
        uint64_t read_id_low;
        uint64_t read_id_high;
        uint64_t byte_offset;  // Start of this read's ADC samples in the samples file.
        uint32_t sample_count;
        float shift;
        float scale;
        float calibration_offset;
        float calibration_scale;
        char scaling_method[8];
        uint64_t pod5_sample_offset;  // First exported sample in the parent POD5 signal.
        uint64_t pod5_read_id_low;    // Parent POD5 UUID, or read_id when not split.
        uint64_t pod5_read_id_high;
    };

    // Keep the first error and log it, so the user can stop a run that will fail.
    void record_error(std::string message);

    std::mutex m_mutex;
    const std::string m_samples_path;
    const std::string m_index_path;
    std::FILE* m_samples_file;
    std::FILE* m_index_file;
    bool m_finished = false;
    std::vector<IndexEntry> m_index;
    uint64_t m_next_byte_offset = 0;
    std::string m_write_error;
};

}  // namespace dorado
