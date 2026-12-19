#include "player_window_internal.h"

#include "ttplayer/i18n/i18n.h"
#include "ttplayer/ui/online_radio.h"

#include <algorithm>
#include <commctrl.h>

namespace ttplayer::ui {
using namespace detail;
namespace {

using namespace online_radio;

struct DialogTemplate {
    DLGTEMPLATE dialog;
    WORD menu{}, window_class{}, title{};
    WORD font_size{8};
    wchar_t font_face[13]{L"MS Shell Dlg"};

    DialogTemplate(short width, short height)
        : dialog{WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT,
                 0, 0, 0, 0, width, height} {
        if (i18n::EnglishLayout()) dialog.cx = static_cast<short>(width * 3 / 2);
    }
};

HWND Control(HWND parent, const wchar_t* type, const wchar_t* text,
             DWORD style, int id, RECT rect) {
    i18n::MapDialogRect(parent, &rect);
    const auto child = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style,
        rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
        parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
    const auto font = SendMessageW(parent, WM_GETFONT, 0, 0);
    SendMessageW(child, WM_SETFONT, font, TRUE);
    return child;
}

void Center(HWND window) {
    RECT bounds{}, owner{};
    GetWindowRect(window, &bounds);
    GetWindowRect(GetParent(window), &owner);
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromWindow(GetParent(window),
            MONITOR_DEFAULTTONEAREST), &monitor)) return;
    const auto width = bounds.right - bounds.left;
    const auto height = bounds.bottom - bounds.top;
    SetWindowPos(window, nullptr,
        std::max(monitor.rcWork.left, std::min((owner.left + owner.right - width) / 2,
            monitor.rcWork.right - width)),
        std::max(monitor.rcWork.top, std::min((owner.top + owner.bottom - height) / 2,
            monitor.rcWork.bottom - height)),
        0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

constexpr int kStationList = 1001;
constexpr int kBtnPlay = 1002;
constexpr int kBtnAdd = 1003;
constexpr int kBtnRemove = 1004;
constexpr int kBtnSave = 1005;
constexpr int kAddName = 1101;
constexpr int kAddUrl = 1102;

struct AddState {
    std::wstring name;
    std::wstring url;
};

INT_PTR CALLBACK AddProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* state = reinterpret_cast<AddState*>(GetWindowLongPtrW(window, DWLP_USER));
    if (message == WM_INITDIALOG) {
        state = reinterpret_cast<AddState*>(lparam);
        SetWindowLongPtrW(window, DWLP_USER, lparam);
        if (!state) return FALSE;
        SetWindowTextW(window, i18n::Literal(L"添加电台"));
        Control(window, L"STATIC", i18n::Literal(L"名称"), 0, 0, {8, 10, 56, 24});
        Control(window, L"EDIT", state->name.c_str(), WS_TABSTOP | WS_BORDER,
            kAddName, {60, 8, 300, 26});
        Control(window, L"STATIC", i18n::Literal(L"地址"), 0, 0, {8, 34, 56, 48});
        Control(window, L"EDIT", state->url.c_str(), WS_TABSTOP | WS_BORDER,
            kAddUrl, {60, 32, 300, 50});
        const auto okay = Control(window, L"BUTTON", i18n::Literal(L"确定"),
            WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK, {160, 64, 224, 82});
        Control(window, L"BUTTON", i18n::Literal(L"取消"), WS_TABSTOP,
            IDCANCEL, {232, 64, 296, 82});
        Center(window);
        SetFocus(okay);
        return FALSE;
    }
    if (message == WM_COMMAND && state) {
        const auto command = LOWORD(wparam);
        if (command == IDOK) {
            wchar_t buffer[1024]{};
            GetDlgItemTextW(window, kAddName, buffer, 1024);
            state->name = buffer;
            GetDlgItemTextW(window, kAddUrl, buffer, 1024);
            state->url = buffer;
        }
        if (command == IDOK || command == IDCANCEL) {
            EndDialog(window, command);
            return TRUE;
        }
    }
    if (message == WM_CLOSE) {
        EndDialog(window, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

bool IsBuiltInIndex(std::size_t index) {
    return index < BuiltInStations().size();
}

struct RadioState {
    std::vector<Station> custom;
    std::vector<Station> visible;
    std::filesystem::path store;
    std::wstring play_url;
    bool saved{true};
};

void RefreshList(HWND window, RadioState* state) {
    const HWND list = GetDlgItem(window, kStationList);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    state->visible = MergeStations(BuiltInStations(), state->custom);
    for (const auto& station : state->visible)
        SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(station.name.c_str()));
    EnableWindow(GetDlgItem(window, kBtnRemove), FALSE);
}

INT_PTR CALLBACK RadioProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* state = reinterpret_cast<RadioState*>(GetWindowLongPtrW(window, DWLP_USER));
    if (message == WM_INITDIALOG) {
        state = reinterpret_cast<RadioState*>(lparam);
        SetWindowLongPtrW(window, DWLP_USER, lparam);
        if (!state) return FALSE;
        SetWindowTextW(window, i18n::Literal(L"在线电台"));
        Control(window, L"LISTBOX", L"", WS_BORDER | WS_TABSTOP | LBS_NOTIFY |
            LBS_HASSTRINGS | WS_VSCROLL, kStationList, {8, 8, 372, 158});
        Control(window, L"BUTTON", i18n::Literal(L"播放"), WS_TABSTOP | BS_DEFPUSHBUTTON,
            kBtnPlay, {8, 166, 80, 186});
        Control(window, L"BUTTON", i18n::Literal(L"添加"), WS_TABSTOP,
            kBtnAdd, {88, 166, 160, 186});
        Control(window, L"BUTTON", i18n::Literal(L"删除"), WS_TABSTOP,
            kBtnRemove, {168, 166, 240, 186});
        Control(window, L"BUTTON", i18n::Literal(L"保存"), WS_TABSTOP,
            kBtnSave, {248, 166, 320, 186});
        Control(window, L"BUTTON", i18n::Literal(L"关闭"), WS_TABSTOP,
            IDCANCEL, {328, 166, 372, 186});
        Center(window);
        RefreshList(window, state);
        return FALSE;
    }
    if (message == WM_COMMAND && state) {
        const auto command = LOWORD(wparam);
        if (command == kBtnPlay ||
            (command == kStationList && HIWORD(wparam) == LBN_DBLCLK)) {
            const auto row = SendDlgItemMessageW(window, kStationList, LB_GETCURSEL, 0, 0);
            if (row != LB_ERR && static_cast<std::size_t>(row) < state->visible.size())
                state->play_url = state->visible[static_cast<std::size_t>(row)].url;
            if (!state->play_url.empty()) EndDialog(window, IDOK);
            return TRUE;
        }
        if (command == kBtnAdd) {
            AddState added;
            const DialogTemplate dialog{300, 92};
            if (DialogBoxIndirectParamW(GetModuleHandleW(nullptr), &dialog.dialog,
                    window, AddProc, reinterpret_cast<LPARAM>(&added)) == IDOK &&
                IsDirectStreamUrl(added.url)) {
                state->custom.push_back({added.name, added.url});
                state->saved = false;
                RefreshList(window, state);
            }
            return TRUE;
        }
        if (command == kBtnRemove) {
            const auto row = SendDlgItemMessageW(window, kStationList, LB_GETCURSEL, 0, 0);
            if (row != LB_ERR) {
                const auto index = static_cast<std::size_t>(row);
                if (!IsBuiltInIndex(index)) {
                    const auto custom_index = index - BuiltInStations().size();
                    if (custom_index < state->custom.size()) {
                        state->custom.erase(state->custom.begin() +
                            static_cast<std::ptrdiff_t>(custom_index));
                        state->saved = false;
                        RefreshList(window, state);
                    }
                }
            }
            return TRUE;
        }
        if (command == kBtnSave) {
            SaveStations(state->store, state->custom);
            state->saved = true;
            return TRUE;
        }
        if (command == IDCANCEL) {
            EndDialog(window, IDCANCEL);
            return TRUE;
        }
    }
    if (message == WM_COMMAND && state && LOWORD(wparam) == kStationList &&
        HIWORD(wparam) == LBN_SELCHANGE)
        EnableWindow(GetDlgItem(window, kBtnRemove),
            SendDlgItemMessageW(window, kStationList, LB_GETCURSEL, 0, 0) != LB_ERR);
    if (message == WM_CLOSE) {
        EndDialog(window, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

} // namespace

void PlayerWindow::ShowOnlineRadioDialog() {
    RadioState state;
    state.store = StationFilePath(settings_.source_path);
    const auto loaded = LoadStations(state.store);
    state.custom = loaded.stations;
    const DialogTemplate dialog{380, 194};
    const auto result = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), &dialog.dialog,
        window_, RadioProc, reinterpret_cast<LPARAM>(&state));
    if (result != IDOK || state.play_url.empty()) return;
    if (!state.saved) SaveStations(state.store, state.custom);
    static_cast<void>(OpenPath(std::filesystem::path(state.play_url), true));
}

void PlayerWindow::AppendOnlineRadioMenu(HMENU menu) const {
    if (!menu) return;
    const auto owner = FindCommandMenu(menu, kCmdPlayUrl);
    if (!owner) return;
    InsertMenuW(owner, kCmdPlayUrl, MF_BYCOMMAND | MF_STRING,
        kCmdOnlineRadio, i18n::Literal(L"在线电台…"));
}

} // namespace ttplayer::ui
