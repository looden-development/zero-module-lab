#pragma once

#include "bus-diagnostics.hpp"

#include <filesystem>

namespace zml {

struct MetaEntries {
    MetaState state;
    std::vector<std::string> names;
};

class MetadataFs {
public:
    virtual ~MetadataFs() = default;
    virtual MetaEntries entries(const std::string& path, std::size_t limit) = 0;
    virtual MetaText resolve(const std::string& path, bool require_link) = 0;
    virtual MetaText read_static(const std::string& path) = 0;
    virtual BusNode inspect_node(const std::string& name) = 0;
};

class LinuxMetadataFs : public MetadataFs {
public:
    explicit LinuxMetadataFs(std::filesystem::path root);
    MetaEntries entries(const std::string& path, std::size_t limit) override;
    MetaText resolve(const std::string& path, bool require_link) override;
    MetaText read_static(const std::string& path) override;
    BusNode inspect_node(const std::string& name) override;

private:
    std::filesystem::path root_;
    std::filesystem::path local_path(const std::string& path) const;
};

BusSnapshot collect_bus_snapshot(MetadataFs& fs);
BusSnapshot linux_bus_snapshot();

} // namespace zml
