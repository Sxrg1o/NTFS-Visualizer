#pragma once

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fs_analyzer/core/context.h"
#include "logic/fs_handler.h"
#include "logic/ntfs_models.h"

namespace logic {

// NTFS handler: facade over the NTFS parsing core. Every method returns
// ready-to-display models. Methods are serialized with a mutex so the handler
// can be used from worker threads.
class NtfsHandler : public FsHandler {
public:
    // Opens and validates an NTFS image (or a raw partition when
    // `is_partition`). Returns nullptr and fills `error` on failure. The GUI
    // uses open_handler(), which accepts any supported file system.
    static std::unique_ptr<NtfsHandler> open(const std::string& path, bool is_partition, std::string* error);
    // Loads the metadata of a context already identified as NTFS
    static std::unique_ptr<NtfsHandler> create(std::unique_ptr<FileSystemContext> context, const std::string& path,
                                               bool is_partition, std::string* error);

    BootSectorInfo boot_sector_info() override;
    DataAreaInfo data_area_info() override;
    ClusterChunk cluster_chunk(uint64_t page) override;
    std::vector<uint8_t> raw_cluster_bytes(uint64_t cluster_number) override;
    uint64_t cluster_byte_offset(uint64_t cluster_number) const override;

    uint64_t mft_entry_count();
    // Allocated entries starting at `start_entry`; second = slots examined
    std::pair<std::vector<MFTEntrySummary>, size_t> mft_entries_paginated(uint64_t start_entry, int count);
    std::optional<MFTEntrySummary> mft_entry_summary(uint64_t entry_number);

    AttributeDetail parsed_attribute_detail(uint64_t entry_number, const AttributeSummary& attr);
    std::vector<uint8_t> raw_attribute_bytes(uint64_t mft_entry, uint32_t type, uint16_t attr_id,
                                             uint64_t offset, uint64_t size);
    std::optional<MFTEntryLayout> mft_entry_layout(uint64_t entry_number);
    std::unique_ptr<IndexTreeDisplayNode> index_tree(uint64_t entry_number, const std::string& name);
    // Owner and permissions of a file
    std::optional<SecurityDetail> security_detail(uint64_t entry_number);
    // A $Secure:$SDS entry field by field, as an attribute of $Secure. nullopt if not in $SII
    std::optional<AttributeDetail> sds_entry_detail(uint32_t security_id);

    // $Extend/$UsnJrnl: its $Max values and where its records are
    UsnJournalInfo usn_journal_info();
    // Records of one page of $J (pages of USN_JOURNAL_PAGE_SIZE bytes from data_start)
    UsnJournalPage usn_journal_page(uint64_t page);
    // The record at `offset` of $J field by field, as an attribute of $UsnJrnl
    std::optional<AttributeDetail> usn_record_detail(uint64_t offset);

    static constexpr uint64_t USN_JOURNAL_PAGE_SIZE = 16 * ntfs::USN_PAGE_SIZE;

private:
    NtfsHandler(const std::string& path, bool is_partition) : FsHandler(FSType::FS_NTFS, path, is_partition) {}
    MFTEntrySummary build_summary(ntfs::MFTEntry& entry);
    std::vector<AttributeField> parse_fields(uint32_t type, const std::vector<uint8_t>& data);

    std::unique_ptr<FileSystemContext> context_;
    DataAreaInfo data_area_;
    std::mutex mutex_;
};

} // namespace logic
