#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ttplayer::ui::online_radio {

struct Station {
    std::wstring name;
    std::wstring url;
};

struct StreamTitle {
    std::wstring artist;
    std::wstring title;
};

struct StationFile {
    std::vector<Station> stations;
    std::wstring error;
};

const std::vector<Station>& BuiltInStations();

bool IsDirectStreamUrl(std::wstring_view url) noexcept;

std::optional<StreamTitle> ParseStreamTitle(std::string_view metadata);

StationFile LoadStations(const std::filesystem::path& file);

bool SaveStations(const std::filesystem::path& file,
                  const std::vector<Station>& stations);

std::vector<Station> MergeStations(const std::vector<Station>& builtin,
                                   const std::vector<Station>& custom);

std::filesystem::path StationFilePath(const std::filesystem::path& source_path);

} // namespace ttplayer::ui::online_radio
