#include "ttplayer/ui/online_radio.h"

#include "ttplayer/core/text.h"

#include <algorithm>
#include <cwctype>
#include <exception>
#include <system_error>

namespace ttplayer::ui::online_radio {
namespace {

constexpr std::wstring_view kHttp = L"http://";
constexpr std::wstring_view kHttps = L"https://";
constexpr std::wstring_view kStreamTitle = "StreamTitle='";

bool HasScheme(std::wstring_view url, std::wstring_view scheme) noexcept {
    return url.size() > scheme.size() &&
        std::equal(scheme.begin(), scheme.end(), url.begin(),
            [](wchar_t expected, wchar_t actual) noexcept {
                return expected == static_cast<wchar_t>(std::towlower(actual));
            });
}

bool HasExtension(std::wstring_view url, std::wstring_view extension) noexcept {
    const auto query = url.find_first_of(L"?#");
    const auto path = query == std::wstring_view::npos ? url : url.substr(0, query);
    if (path.size() <= extension.size()) return false;
    const auto candidate = path.substr(path.size() - extension.size());
    return std::equal(extension.begin(), extension.end(), candidate.begin(),
        [](wchar_t expected, wchar_t actual) noexcept {
            return expected == static_cast<wchar_t>(std::towlower(actual));
        });
}

std::wstring Trim(std::wstring_view value) {
    const auto first = value.find_first_not_of(L" \t\r\n");
    if (first == std::wstring_view::npos) return {};
    const auto last = value.find_last_not_of(L" \t\r\n");
    return std::wstring(value.substr(first, last - first + 1));
}

} // namespace

const std::vector<Station>& BuiltInStations() {
    // These endpoints were verified as direct MP3/ICY streams. HLS playlists
    // are excluded because the audio layer has no HLS demuxer.
    static const std::vector<Station> stations{
        {L"SomaFM Groove Salad", L"https://ice1.somafm.com/groovesalad-128-mp3"},
        {L"SomaFM Drone Zone", L"https://ice1.somafm.com/dronezone-128-mp3"},
        {L"SomaFM Bootliquor", L"https://ice1.somafm.com/bootliquor-128-mp3"},
        {L"SomaFM Sonic Universe", L"https://ice1.somafm.com/sonicuniverse-128-mp3"},
        {L"SomaFM 7 Soul", L"https://ice1.somafm.com/7soul-128-mp3"},
    };
    return stations;
}

bool IsDirectStreamUrl(std::wstring_view url) noexcept {
    const bool http = HasScheme(url, kHttp);
    const bool https = HasScheme(url, kHttps);
    if (!http && !https) return false;
    const auto scheme_end = url.find(L"://");
    if (scheme_end == std::wstring_view::npos) return false;
    const auto host_begin = scheme_end + 3;
    if (host_begin >= url.size()) return false;
    const auto host_end = url.find_first_of(L"/?#", host_begin);
    if (host_end == host_begin) return false;
    if (HasExtension(url, L".m3u8")) return false;
    if (HasExtension(url, L".m3u")) return false;
    if (HasExtension(url, L".pls")) return false;
    return true;
}

std::optional<StreamTitle> ParseStreamTitle(std::string_view metadata) {
    const auto key = metadata.find(kStreamTitle);
    if (key == std::string_view::npos) return std::nullopt;
    const auto value_begin = key + kStreamTitle.size();
    const auto value_end = metadata.find("';", value_begin);
    if (value_end == std::string_view::npos) return std::nullopt;
    std::wstring title;
    try {
        title = core::Utf8ToWide(metadata.substr(value_begin, value_end - value_begin));
    } catch (const std::exception&) {
        return std::nullopt;
    }
    const auto split = title.find(L" - ");
    if (split == std::wstring::npos) return StreamTitle{{}, std::move(title)};
    StreamTitle result;
    result.artist = title.substr(0, split);
    result.title = title.substr(split + 3);
    return result;
}

StationFile LoadStations(const std::filesystem::path& file) {
    StationFile result;
    std::error_code error;
    if (!std::filesystem::exists(file, error) || error) return result;
    std::string bytes;
    try {
        bytes = core::ReadUtf8Text(file);
    } catch (const std::exception& exception) {
        result.error = core::Utf8ToWide(exception.what());
        return result;
    }
    std::wstring text;
    try {
        text = core::Utf8ToWide(bytes);
    } catch (const std::exception&) {
        result.error = L"电台文件不是有效的 UTF-8 文本。";
        return result;
    }
    std::size_t position = 0;
    while (position <= text.size()) {
        const auto newline = text.find(L'\n', position);
        const auto line = newline == std::wstring::npos
            ? std::wstring_view(text).substr(position)
            : std::wstring_view(text).substr(position, newline - position);
        const auto trimmed = Trim(line);
        if (!trimmed.empty()) {
            const auto separator = trimmed.find(L'\t');
            if (separator != std::wstring::npos) {
                const auto name = Trim(std::wstring_view(trimmed).substr(0, separator));
                const auto url = Trim(std::wstring_view(trimmed).substr(separator + 1));
                if (!name.empty() && IsDirectStreamUrl(url)) result.stations.push_back({name, url});
            }
        }
        if (newline == std::wstring::npos) break;
        position = newline + 1;
    }
    return result;
}

bool SaveStations(const std::filesystem::path& file,
                  const std::vector<Station>& stations) {
    std::wstring text;
    for (const auto& station : stations) {
        const auto name = Trim(station.name);
        const auto url = Trim(station.url);
        if (name.empty() || !IsDirectStreamUrl(url)) continue;
        text += name;
        text += L'\t';
        text += url;
        text += L'\n';
    }
    std::error_code error;
    if (!file.parent_path().empty())
        std::filesystem::create_directories(file.parent_path(), error);
    if (error) return false;
    try {
        core::WriteFileAtomically(file, core::WideToUtf8(text));
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

std::vector<Station> MergeStations(const std::vector<Station>& builtin,
                                   const std::vector<Station>& custom) {
    std::vector<Station> result = builtin;
    for (const auto& station : custom) {
        const auto existing = std::find_if(result.begin(), result.end(),
            [&](const Station& value) noexcept { return value.url == station.url; });
        if (existing == result.end()) result.push_back(station);
    }
    return result;
}

std::filesystem::path StationFilePath(const std::filesystem::path& source_path) {
    if (source_path.empty()) return {};
    return source_path.parent_path() / L"PluginState" / L"online_radio.txt";
}

} // namespace ttplayer::ui::online_radio
