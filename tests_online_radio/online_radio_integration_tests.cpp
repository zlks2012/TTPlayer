#include "ttplayer/ui/online_radio.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace ttplayer::ui::online_radio;

namespace {

int failures = 0;

void Check(bool condition, const char* name) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL " << name << '\n';
    }
}

void TestBuiltInStations() {
    const auto& stations = BuiltInStations();
    Check(stations.size() >= 5, "built-in stations count");
    for (const auto& station : stations) {
        Check(IsDirectStreamUrl(station.url), "built-in url is direct stream");
        Check(!station.name.empty(), "built-in station has name");
    }
}

void TestUrlValidation() {
    Check(IsDirectStreamUrl(L"https://ice1.somafm.com/groovesalad-128-mp3"), "https mp3");
    Check(IsDirectStreamUrl(L"http://example.com/live/stream"), "http direct");
    Check(!IsDirectStreamUrl(L"https://example.com/live.m3u8"), "reject m3u8");
    Check(!IsDirectStreamUrl(L"http://example.com/a.m3u?x=1"), "reject m3u with query");
    Check(!IsDirectStreamUrl(L"ftp://example.com/live"), "reject ftp");
    Check(!IsDirectStreamUrl(L"https://"), "reject empty host");
    Check(!IsDirectStreamUrl(L"not-a-url"), "reject plain text");
    Check(!IsDirectStreamUrl(L"https://example.com/a.pls"), "reject pls");
}

void TestStreamTitleParsing() {
    const auto split = ParseStreamTitle("StreamTitle='Artist - Title';StreamUrl='x';");
    Check(split.has_value(), "parse stream title exists");
    Check(split && split->artist == L"Artist", "parse artist");
    Check(split && split->title == L"Title", "parse title");
    const auto plain = ParseStreamTitle("StreamTitle='Only Title';");
    Check(plain.has_value() && plain->artist.empty(), "parse plain title");
    Check(plain && plain->title == L"Only Title", "parse plain title value");
    Check(!ParseStreamTitle("icyname=x").has_value(), "reject metadata without title");
}

void TestPersistence() {
    const auto directory = std::filesystem::temp_directory_path() /
        ("ttp_online_radio_test_" + std::to_string(::GetCurrentProcessId()));
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    const auto file = directory / L"online_radio.txt";
    const std::vector<Station> stations{
        {L"测试电台一", L"https://example.com/one"},
        {L"测试电台二", L"http://example.com/two"},
    };
    Check(SaveStations(file, stations), "save stations");
    const auto loaded = LoadStations(file);
    Check(loaded.error.empty(), "load stations without error");
    Check(loaded.stations.size() == 2, "load stations count");
    Check(loaded.stations[0].name == L"测试电台一", "load first station name");
    Check(loaded.stations[1].url == L"http://example.com/two", "load second station url");
    const auto merged = MergeStations(BuiltInStations(), loaded.stations);
    Check(merged.size() == BuiltInStations().size() + 2, "merge distinct stations");
    std::filesystem::remove_all(directory, error);
}

void TestStationFilePath() {
    const auto path = StationFilePath(L"C:\\Player\\TTPlayer.exe");
    Check(path == L"C:\\Player\\PluginState\\online_radio.txt", "station file path");
    Check(StationFilePath(L"").empty(), "empty source path");
}

} // namespace

int main() {
    TestBuiltInStations();
    TestUrlValidation();
    TestStreamTitleParsing();
    TestPersistence();
    TestStationFilePath();
    if (failures != 0) {
        std::cerr << failures << " checks failed\n";
        return 1;
    }
    std::cout << "online_radio integration tests passed\n";
    return 0;
}
