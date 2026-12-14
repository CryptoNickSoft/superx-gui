#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <shobjidl.h>
#include <windowsx.h>

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>

namespace {

const wchar_t* kAppName = L"superX";
const wchar_t* kAppVersion = L"0.3";

enum {
  ID_OPEN_IMAGE = 1001,
  ID_OPEN_PROJECT,
  ID_INFO,
  ID_UNPACK,
  ID_MAKE,
  ID_VERIFY,
  ID_EXTRACT,
  ID_JOIN,
  ID_SPLIT,
  ID_REMOVE,
  ID_DOCTOR,
  ID_REFRESH,
  ID_SETTINGS,
  ID_CANCEL,
  ID_HELP,
  ID_ABOUT,
  ID_EXIT
};

const UINT WM_APP_LOG = WM_APP + 1;
const UINT WM_APP_PROGRESS = WM_APP + 2;
const UINT WM_APP_DONE = WM_APP + 3;

const int kSidebar = 232;
const int kPad = 16;

struct Palette {
  COLORREF bg, card, text, muted, accent, border, track, hover, pressed;
};

Palette g_pal;
bool g_dark = false;

bool SystemUsesDark() {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER,
                    L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0,
                    KEY_READ, &key) != ERROR_SUCCESS) {
    return false;
  }
  DWORD value = 1;
  DWORD size = sizeof(value);
  DWORD type = 0;
  RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type, (LPBYTE)&value, &size);
  RegCloseKey(key);
  return value == 0;
}

void UpdatePalette() {
  if (g_dark) {
    g_pal = {RGB(18, 21, 26), RGB(30, 34, 41), RGB(230, 233, 239), RGB(148, 158, 172),
             RGB(91, 141, 239), RGB(44, 50, 60), RGB(42, 48, 58), RGB(38, 44, 54),
             RGB(48, 56, 68)};
  } else {
    g_pal = {RGB(244, 246, 249), RGB(255, 255, 255), RGB(31, 41, 55), RGB(107, 114, 128),
             RGB(47, 111, 237), RGB(227, 232, 240), RGB(230, 234, 242), RGB(238, 243, 252),
             RGB(225, 234, 251)};
  }
}

struct Settings {
  std::wstring exe;
  std::wstring outdir;
  std::wstring layout = L"exact";
  std::wstring theme = L"system";
  bool sparse = false;
  bool check_images = false;
  bool save_log = false;
};

struct PartRow {
  std::wstring name;
  std::wstring group;
  std::wstring size;
  std::wstring attrs;
  std::wstring extents;
};

HINSTANCE g_hinst = nullptr;
HWND g_hwnd = nullptr;
HWND g_path = nullptr;
HWND g_table = nullptr;
HWND g_log = nullptr;
HWND g_status = nullptr;
HWND g_cancel = nullptr;
HWND g_hover = nullptr;
int g_menu_hot = -1;
HMENU g_menu = nullptr;
std::vector<RECT> g_menu_rects;
const int kMenuBar = 30;
WNDPROC g_button_proc = nullptr;
WNDPROC g_header_proc = nullptr;
LRESULT CALLBACK ButtonProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
std::vector<HWND> g_buttons;

HFONT g_font = nullptr;
HFONT g_font_bold = nullptr;
HFONT g_font_small = nullptr;
HFONT g_mono = nullptr;
HFONT g_icons = nullptr;
HFONT g_title = nullptr;

HBRUSH g_bg_brush = nullptr;
HBRUSH g_card_brush = nullptr;
HBRUSH g_border_brush = nullptr;
HPEN g_border_pen = nullptr;

using SetPreferredAppModeFn = int(WINAPI*)(int);
using AllowDarkModeForWindowFn = BOOL(WINAPI*)(HWND, BOOL);
using FlushMenuThemesFn = void(WINAPI*)();

SetPreferredAppModeFn g_set_app_mode = nullptr;
AllowDarkModeForWindowFn g_allow_dark = nullptr;
FlushMenuThemesFn g_flush_menu = nullptr;

Settings g_settings;
std::wstring g_image;
std::wstring g_project;
std::wstring g_pending_folder;
std::wstring g_task_title;
HANDLE g_process = nullptr;
bool g_running = false;
bool g_capture = false;
std::wstring g_capture_text;
int g_percent = -1;
std::vector<PartRow> g_rows;

std::wstring Utf8ToWide(const std::string& text) {
  if (text.empty()) return std::wstring();
  int need = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
  if (need <= 0) return std::wstring();
  std::wstring out((size_t)need, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), &out[0], need);
  return out;
}

std::string WideToUtf8(const std::wstring& text) {
  if (text.empty()) return std::string();
  int need = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr,
                                 nullptr);
  if (need <= 0) return std::string();
  std::string out((size_t)need, '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), &out[0], need, nullptr, nullptr);
  return out;
}

bool FileExistsW(const std::wstring& path) {
  DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirExistsW(const std::wstring& path) {
  DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

std::wstring ExeDir() {
  wchar_t path[MAX_PATH * 4];
  DWORD n = GetModuleFileNameW(nullptr, path, (DWORD)(sizeof(path) / sizeof(path[0])));
  if (n == 0) return L".";
  std::wstring full(path, n);
  size_t pos = full.find_last_of(L"\\/");
  if (pos == std::wstring::npos) return L".";
  return full.substr(0, pos);
}

std::wstring FullPath(const std::wstring& path) {
  wchar_t buf[32768];
  DWORD n = GetFullPathNameW(path.c_str(), 32768, buf, nullptr);
  if (n == 0 || n >= 32768) return path;
  return std::wstring(buf, n);
}

bool IsAbsolutePath(const std::wstring& path) {
  if (path.size() >= 2 && path[1] == L':') return true;
  return path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\';
}

std::wstring ToAbsolute(const std::wstring& path) {
  if (path.empty()) return path;
  if (IsAbsolutePath(path)) return FullPath(path);
  return FullPath(ExeDir() + L"\\" + path);
}

std::vector<std::wstring> SplitPath(const std::wstring& path) {
  std::vector<std::wstring> parts;
  size_t i = 0;
  if (path.size() >= 2 && path[1] == L':') {
    parts.push_back(path.substr(0, 2));
    i = 2;
  }
  while (i < path.size()) {
    while (i < path.size() && (path[i] == L'\\' || path[i] == L'/')) ++i;
    const size_t start = i;
    while (i < path.size() && path[i] != L'\\' && path[i] != L'/') ++i;
    if (i > start) parts.push_back(path.substr(start, i - start));
  }
  return parts;
}

std::wstring ToRelative(const std::wstring& path) {
  if (path.empty()) return path;
  const std::wstring full = ToAbsolute(path);
  const std::wstring base = ExeDir();
  const std::vector<std::wstring> target = SplitPath(full);
  const std::vector<std::wstring> origin = SplitPath(base);
  if (target.empty() || origin.empty()) return full;
  if (_wcsicmp(target[0].c_str(), origin[0].c_str()) != 0) return full;

  size_t common = 1;
  while (common < target.size() && common < origin.size() &&
         _wcsicmp(target[common].c_str(), origin[common].c_str()) == 0) {
    ++common;
  }

  std::wstring relative;
  for (size_t i = common; i < origin.size(); ++i) {
    if (!relative.empty()) relative += L"\\";
    relative += L"..";
  }
  for (size_t i = common; i < target.size(); ++i) {
    if (!relative.empty()) relative += L"\\";
    relative += target[i];
  }
  if (relative.empty()) relative = L".";
  int ups = 0;
  for (size_t i = 0; i + 1 < relative.size() && relative.compare(i, 2, L"..") == 0; i += 3) ++ups;
  if (ups > 2) return full;
  return relative;
}

std::wstring DetectSuperx() {
  const std::wstring dir = ExeDir();
  wchar_t self[MAX_PATH * 4];
  DWORD self_len = GetModuleFileNameW(nullptr, self, (DWORD)(sizeof(self) / sizeof(self[0])));
  const std::wstring self_path = self_len > 0 ? std::wstring(self, self_len) : std::wstring();
  const wchar_t* candidates[] = {L"\\superx\\superx.exe", L"\\..\\..\\superx\\bin\\superx.exe",
                                 L"\\..\\bin\\superx.exe"};
  for (const wchar_t* rel : candidates) {
    std::wstring path = FullPath(dir + rel);
    if (lstrcmpiW(path.c_str(), self_path.c_str()) == 0) continue;
    if (FileExistsW(path)) return path;
  }
  wchar_t found[MAX_PATH * 4];
  DWORD n = SearchPathW(nullptr, L"superx.exe", nullptr, (DWORD)(sizeof(found) / sizeof(found[0])),
                        found, nullptr);
  if (n > 0 && n < (DWORD)(sizeof(found) / sizeof(found[0]))) {
    std::wstring path(found, n);
    if (lstrcmpiW(path.c_str(), self_path.c_str()) != 0) return path;
  }
  return std::wstring();
}

std::wstring SettingsPath() {
  wchar_t appdata[MAX_PATH * 4];
  DWORD n =
      GetEnvironmentVariableW(L"APPDATA", appdata, (DWORD)(sizeof(appdata) / sizeof(appdata[0])));
  std::wstring dir = (n > 0 && n < (DWORD)(sizeof(appdata) / sizeof(appdata[0])))
                         ? std::wstring(appdata, n)
                         : ExeDir();
  dir += L"\\superX";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir + L"\\settings.ini";
}

void NormalizeSettingsFile(const std::wstring& path) {
  HANDLE input = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (input == INVALID_HANDLE_VALUE) return;
  LARGE_INTEGER size{};
  if (!GetFileSizeEx(input, &size) || size.QuadPart < 3 || size.QuadPart > (1 << 20)) {
    CloseHandle(input);
    return;
  }
  std::string data((size_t)size.QuadPart, '\0');
  DWORD got = 0;
  ReadFile(input, &data[0], (DWORD)data.size(), &got, nullptr);
  CloseHandle(input);
  data.resize(got);
  if (data.size() < 3 || (unsigned char)data[0] != 0xEF || (unsigned char)data[1] != 0xBB ||
      (unsigned char)data[2] != 0xBF) {
    return;
  }
  data.erase(0, 3);
  HANDLE output = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
  if (output == INVALID_HANDLE_VALUE) return;
  DWORD written = 0;
  WriteFile(output, data.data(), (DWORD)data.size(), &written, nullptr);
  CloseHandle(output);
}

void LoadSettings() {
  const std::wstring path = SettingsPath();
  NormalizeSettingsFile(path);
  wchar_t buf[32768];
  auto read = [&](const wchar_t* key, const wchar_t* def) {
    buf[0] = 0;
    GetPrivateProfileStringW(L"superX", key, def, buf,
                             (DWORD)(sizeof(buf) / sizeof(buf[0])), path.c_str());
    return std::wstring(buf);
  };
  g_settings.exe = ToAbsolute(read(L"exe", L""));
  g_settings.outdir = ToAbsolute(read(L"outdir", L""));
  g_settings.layout = read(L"layout", L"exact");
  g_settings.theme = read(L"theme", L"system");
  g_settings.sparse = GetPrivateProfileIntW(L"superX", L"sparse", 0, path.c_str()) != 0;
  g_settings.check_images =
      GetPrivateProfileIntW(L"superX", L"check_images", 0, path.c_str()) != 0;
  g_settings.save_log = GetPrivateProfileIntW(L"superX", L"save_log", 0, path.c_str()) != 0;
  if (g_settings.layout != L"exact" && g_settings.layout != L"auto") g_settings.layout = L"exact";
  if (g_settings.theme != L"system" && g_settings.theme != L"light" &&
      g_settings.theme != L"dark") {
    g_settings.theme = L"system";
  }
  if (g_settings.exe.empty() || !FileExistsW(g_settings.exe)) g_settings.exe = DetectSuperx();
}

void SaveSettings() {
  const std::wstring path = SettingsPath();
  const std::wstring exe = ToRelative(g_settings.exe);
  const std::wstring outdir = ToRelative(g_settings.outdir);
  WritePrivateProfileStringW(L"superX", L"exe", exe.c_str(), path.c_str());
  WritePrivateProfileStringW(L"superX", L"outdir", outdir.c_str(), path.c_str());
  WritePrivateProfileStringW(L"superX", L"layout", g_settings.layout.c_str(), path.c_str());
  WritePrivateProfileStringW(L"superX", L"theme", g_settings.theme.c_str(), path.c_str());
  WritePrivateProfileStringW(L"superX", L"sparse", g_settings.sparse ? L"1" : L"0", path.c_str());
  WritePrivateProfileStringW(L"superX", L"check_images", g_settings.check_images ? L"1" : L"0",
                             path.c_str());
  WritePrivateProfileStringW(L"superX", L"save_log", g_settings.save_log ? L"1" : L"0",
                             path.c_str());
}

void BuildMenu();
void PaintMenuBar(HDC dc, int width);
int MenuIndexAt(int x, int y);

void InitDarkModeApi() {
  HMODULE module = LoadLibraryW(L"uxtheme.dll");
  if (module == nullptr) return;
  g_set_app_mode =
      reinterpret_cast<SetPreferredAppModeFn>(GetProcAddress(module, MAKEINTRESOURCEA(135)));
#if defined(_WIN64)
  g_allow_dark =
      reinterpret_cast<AllowDarkModeForWindowFn>(GetProcAddress(module, MAKEINTRESOURCEA(136)));
#endif
  g_flush_menu = reinterpret_cast<FlushMenuThemesFn>(GetProcAddress(module, MAKEINTRESOURCEA(104)));
}

HHOOK g_cbt_hook = nullptr;

LRESULT CALLBACK CbtProc(int code, WPARAM wparam, LPARAM lparam) {
  if (code == HCBT_ACTIVATE) {
    HWND hwnd = reinterpret_cast<HWND>(wparam);
    if (hwnd != nullptr) {
      wchar_t cls[64] = {0};
      GetClassNameW(hwnd, cls, 64);
      if (wcscmp(cls, L"#32770") == 0) {
        BOOL dark = g_dark ? TRUE : FALSE;
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
        if (g_allow_dark != nullptr) g_allow_dark(hwnd, dark);
        SetWindowTheme(hwnd, g_dark ? L"DarkMode_Explorer" : nullptr, nullptr);
        if (g_bg_brush != nullptr) {
          SetClassLongPtrW(hwnd, GCLP_HBRBACKGROUND, (LONG_PTR)g_bg_brush);
        }
        RedrawWindow(hwnd, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW | RDW_ALLCHILDREN);
      }
    }
  }
  return CallNextHookEx(g_cbt_hook, code, wparam, lparam);
}

void ApplyDarkMode() {
  if (g_set_app_mode != nullptr) g_set_app_mode(g_dark ? 2 : 3);
  if (g_allow_dark != nullptr) {
    if (g_hwnd != nullptr) g_allow_dark(g_hwnd, g_dark ? TRUE : FALSE);
    if (g_log != nullptr) g_allow_dark(g_log, g_dark ? TRUE : FALSE);
    if (g_table != nullptr) g_allow_dark(g_table, g_dark ? TRUE : FALSE);
  }
  if (g_flush_menu != nullptr) g_flush_menu();

  SetWindowTheme(g_hwnd, g_dark ? L"DarkMode_Explorer" : nullptr, nullptr);
  SetWindowTheme(g_log, g_dark ? L"DarkMode_Explorer" : nullptr, nullptr);
  SetWindowTheme(g_table, g_dark ? L"DarkMode_Explorer" : nullptr, nullptr);
}

bool g_applying_theme = false;

void ApplyTheme() {
  if (g_applying_theme) return;
  g_applying_theme = true;
  g_dark = g_settings.theme == L"dark" ||
           (g_settings.theme != L"light" && SystemUsesDark());
  UpdatePalette();
  if (g_bg_brush) DeleteObject(g_bg_brush);
  if (g_card_brush) DeleteObject(g_card_brush);
  if (g_border_brush) DeleteObject(g_border_brush);
  if (g_border_pen) DeleteObject(g_border_pen);
  g_bg_brush = CreateSolidBrush(g_pal.bg);
  g_card_brush = CreateSolidBrush(g_pal.card);
  g_border_brush = CreateSolidBrush(g_pal.border);
  g_border_pen = CreatePen(PS_SOLID, 1, g_pal.border);
  if (g_table) {
    ListView_SetBkColor(g_table, g_pal.card);
    ListView_SetTextBkColor(g_table, g_pal.card);
    ListView_SetTextColor(g_table, g_pal.text);
    InvalidateRect(g_table, nullptr, TRUE);
  }
  if (g_log) InvalidateRect(g_log, nullptr, TRUE);
  if (g_hwnd) {
    BOOL dark = g_dark ? TRUE : FALSE;
    DwmSetWindowAttribute(g_hwnd, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(g_hwnd, 19, &dark, sizeof(dark));
    InvalidateRect(g_hwnd, nullptr, TRUE);
  }
  ApplyDarkMode();
  g_applying_theme = false;
}

void AppendLog(const std::wstring& line) {
  if (g_log == nullptr) return;
  int len = GetWindowTextLengthW(g_log);
  if (len > 800000) {
    SetWindowTextW(g_log, L"(лог очищен)\r\n");
    len = GetWindowTextLengthW(g_log);
  }
  SendMessageW(g_log, EM_SETSEL, (WPARAM)len, (LPARAM)len);
  std::wstring chunk = (len > 0 ? L"\r\n" : L"") + line;
  SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)chunk.c_str());
  SendMessageW(g_log, EM_SCROLLCARET, 0, 0);
}

void SetStatus(const std::wstring& text) {
  if (g_status != nullptr) SetWindowTextW(g_status, text.c_str());
}

std::wstring QuoteArg(const std::wstring& arg) { return L"\"" + arg + L"\""; }

std::vector<std::wstring> MakeArgs(std::initializer_list<std::wstring> items) {
  std::vector<std::wstring> args;
  for (const auto& item : items) args.push_back(item);
  return args;
}

const wchar_t* GlyphFor(int id) {
  switch (id) {
    case ID_OPEN_IMAGE:
      return L"\uE8B7";
    case ID_INFO:
      return L"\uE946";
    case ID_UNPACK:
      return L"\uE896";
    case ID_MAKE:
      return L"\uE898";
    case ID_VERIFY:
      return L"\uE73E";
    case ID_EXTRACT:
      return L"\uE8A5";
    case ID_JOIN:
      return L"\uE71B";
    case ID_SPLIT:
      return L"\uE8C6";
    case ID_REMOVE:
      return L"\uE74D";
    case ID_DOCTOR:
      return L"\uE90F";
    case ID_REFRESH:
      return L"\uE72C";
    case ID_SETTINGS:
      return L"\uE713";
    case ID_HELP:
      return L"\uE897";
    case ID_ABOUT:
      return L"\uE77B";
    case ID_CANCEL:
      return L"\uE711";
    default:
      return L"\uE946";
  }
}

void UpdateUi() {
  for (HWND button : g_buttons) {
    EnableWindow(button, !g_running);
    InvalidateRect(button, nullptr, TRUE);
  }
  if (g_cancel != nullptr) {
    EnableWindow(g_cancel, g_running);
    InvalidateRect(g_cancel, nullptr, TRUE);
  }
}

void PostLogLine(const char* data, size_t len) {
  std::string* text = new std::string(data, len);
  PostMessageW(g_hwnd, WM_APP_LOG, 0, (LPARAM)text);
}

DWORD WINAPI ReaderThread(LPVOID param) {
  HANDLE pipe = (HANDLE)param;
  std::string carry;
  char buf[4096];
  for (;;) {
    DWORD got = 0;
    if (!ReadFile(pipe, buf, sizeof(buf), &got, nullptr) || got == 0) break;
    carry.append(buf, got);
    size_t pos = 0;
    while ((pos = carry.find('\n')) != std::string::npos) {
      std::string line = carry.substr(0, pos);
      carry.erase(0, pos + 1);
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.rfind("@progress ", 0) == 0) {
        unsigned long long done = 0;
        unsigned long long total = 0;
        if (std::sscanf(line.c_str(), "@progress %llu %llu", &done, &total) == 2 && total > 0) {
          int percent = (int)((done * 100) / total);
          if (percent > 100) percent = 100;
          PostMessageW(g_hwnd, WM_APP_PROGRESS, (WPARAM)percent, 0);
        }
        continue;
      }
      PostLogLine(line.data(), line.size());
    }
  }
  if (!carry.empty()) PostLogLine(carry.data(), carry.size());
  CloseHandle(pipe);
  return 0;
}

DWORD WINAPI WaitThread(LPVOID param) {
  HANDLE process = (HANDLE)param;
  WaitForSingleObject(process, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(process, &code);
  CloseHandle(process);
  PostMessageW(g_hwnd, WM_APP_DONE, (WPARAM)code, 0);
  return 0;
}

bool StartCommand(const std::vector<std::wstring>& args, const std::wstring& title,
                  bool capture = false) {
  if (g_running) return false;
  if (g_settings.exe.empty() || !FileExistsW(g_settings.exe)) {
    MessageBoxW(g_hwnd,
                L"Не найден superx.exe.\nУкажите путь к нему в настройках.",
                kAppName, MB_ICONWARNING);
    return false;
  }

  std::wstring cmdline = QuoteArg(g_settings.exe);
  std::wstring echo;
  for (const auto& arg : args) {
    cmdline += L" ";
    cmdline += QuoteArg(arg);
    if (!echo.empty()) echo += L" ";
    echo += arg;
  }
  if (!capture) AppendLog(L"> superx " + echo);

  SECURITY_ATTRIBUTES sa{};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = TRUE;
  HANDLE out_read = nullptr;
  HANDLE out_write = nullptr;
  HANDLE err_read = nullptr;
  HANDLE err_write = nullptr;
  if (!CreatePipe(&out_read, &out_write, &sa, 0) ||
      !CreatePipe(&err_read, &err_write, &sa, 0)) {
    if (out_read) CloseHandle(out_read);
    if (out_write) CloseHandle(out_write);
    if (err_read) CloseHandle(err_read);
    if (err_write) CloseHandle(err_write);
    MessageBoxW(g_hwnd, L"Не удалось создать каналы для вывода.", kAppName, MB_ICONERROR);
    return false;
  }
  SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(err_read, HANDLE_FLAG_INHERIT, 0);

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = out_write;
  si.hStdError = err_write;
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buffer(cmdline.begin(), cmdline.end());
  buffer.push_back(0);

  BOOL ok = CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                           nullptr, nullptr, &si, &pi);
  CloseHandle(out_write);
  CloseHandle(err_write);
  if (!ok) {
    CloseHandle(out_read);
    CloseHandle(err_read);
    MessageBoxW(g_hwnd, L"Не удалось запустить superx.exe.\nПроверьте путь в настройках.",
                kAppName, MB_ICONERROR);
    return false;
  }

  g_running = true;
  g_process = pi.hProcess;
  g_task_title = title;
  g_capture = capture;
  g_capture_text.clear();
  g_percent = -1;
  CloseHandle(pi.hThread);
  UpdateUi();
  SetStatus(title);
  InvalidateRect(g_hwnd, nullptr, FALSE);

  HANDLE t1 = CreateThread(nullptr, 0, ReaderThread, out_read, 0, nullptr);
  if (t1) CloseHandle(t1);
  HANDLE t2 = CreateThread(nullptr, 0, ReaderThread, err_read, 0, nullptr);
  if (t2) CloseHandle(t2);
  HANDLE t3 = CreateThread(nullptr, 0, WaitThread, pi.hProcess, 0, nullptr);
  if (t3) CloseHandle(t3);
  return true;
}

void SaveLogIfNeeded() {
  if (!g_settings.save_log || g_settings.outdir.empty() || g_log == nullptr) return;
  if (!DirExistsW(g_settings.outdir)) return;
  SYSTEMTIME st{};
  GetLocalTime(&st);
  wchar_t name[128];
  std::swprintf(name, 128, L"\\superX-%04u%02u%02u-%02u%02u%02u.log", st.wYear, st.wMonth,
                st.wDay, st.wHour, st.wMinute, st.wSecond);
  const std::wstring path = g_settings.outdir + name;
  int len = GetWindowTextLengthW(g_log);
  if (len <= 0) return;
  std::wstring text((size_t)len + 1, L'\0');
  GetWindowTextW(g_log, &text[0], len + 1);
  text.resize((size_t)len);
  const std::string utf8 = WideToUtf8(text);
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return;
  DWORD written = 0;
  WriteFile(file, utf8.data(), (DWORD)utf8.size(), &written, nullptr);
  CloseHandle(file);
  AppendLog(L"лог сохранён: " + path);
}

struct FilterSpecs {
  std::vector<std::wstring> storage;
  std::vector<COMDLG_FILTERSPEC> specs;
  explicit FilterSpecs(const wchar_t* filter) {
    const wchar_t* p = filter;
    while (p != nullptr && *p != 0) {
      storage.push_back(p);
      p += wcslen(p) + 1;
      if (*p == 0) break;
      storage.push_back(p);
      p += wcslen(p) + 1;
    }
    for (size_t i = 0; i + 1 < storage.size(); i += 2) {
      COMDLG_FILTERSPEC spec{};
      spec.pszName = storage[i].c_str();
      spec.pszSpec = storage[i + 1].c_str();
      specs.push_back(spec);
    }
  }
};

bool ReadDialogResult(IFileDialog* dialog, std::wstring& out) {
  IShellItem* item = nullptr;
  if (FAILED(dialog->GetResult(&item)) || item == nullptr) return false;
  wchar_t* path = nullptr;
  bool ok = SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path != nullptr;
  if (ok) out = path;
  if (path != nullptr) CoTaskMemFree(path);
  item->Release();
  return ok;
}
bool OpenFileDialog(HWND owner, const wchar_t* filter, const wchar_t* def_ext,
                    std::wstring& path) {
  IFileOpenDialog* dialog = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                              IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog)))) {
    return false;
  }
  FilterSpecs specs(filter);
  if (!specs.specs.empty()) dialog->SetFileTypes((UINT)specs.specs.size(), specs.specs.data());
  if (def_ext != nullptr && *def_ext != 0) dialog->SetDefaultExtension(def_ext);
  if (!path.empty()) dialog->SetFileName(path.c_str());

  FILEOPENDIALOGOPTIONS options = 0;
  if (SUCCEEDED(dialog->GetOptions(&options))) {
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_FILEMUSTEXIST);
  }
  std::wstring result;
  const bool ok = SUCCEEDED(dialog->Show(owner)) && ReadDialogResult(dialog, result);
  dialog->Release();
  if (ok) path = result;
  return ok;
}

bool SaveFileDialog(HWND owner, const wchar_t* filter, const wchar_t* def_ext,
                    const std::wstring& initial, std::wstring& path) {
  IFileSaveDialog* dialog = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
                              IID_IFileSaveDialog, reinterpret_cast<void**>(&dialog)))) {
    return false;
  }
  FilterSpecs specs(filter);
  if (!specs.specs.empty()) dialog->SetFileTypes((UINT)specs.specs.size(), specs.specs.data());
  if (def_ext != nullptr && *def_ext != 0) dialog->SetDefaultExtension(def_ext);
  const std::wstring& seed = initial.empty() ? path : initial;
  if (!seed.empty()) dialog->SetFileName(seed.c_str());

  FILEOPENDIALOGOPTIONS options = 0;
  if (SUCCEEDED(dialog->GetOptions(&options))) {
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_OVERWRITEPROMPT);
  }
  std::wstring result;
  const bool ok = SUCCEEDED(dialog->Show(owner)) && ReadDialogResult(dialog, result);
  dialog->Release();
  if (ok) path = result;
  return ok;
}

bool PickFolder(HWND owner, std::wstring& path) {
  IFileOpenDialog* dialog = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                              IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog)))) {
    return false;
  }
  FILEOPENDIALOGOPTIONS options = 0;
  if (SUCCEEDED(dialog->GetOptions(&options))) {
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
  }
  dialog->SetTitle(L"Выберите каталог");
  std::wstring result;
  const bool ok = SUCCEEDED(dialog->Show(owner)) && ReadDialogResult(dialog, result);
  dialog->Release();
  if (ok) path = result;
  return ok;
}

void CenterWindow(HWND window, HWND owner) {
  RECT rc, orc;
  GetWindowRect(window, &rc);
  GetWindowRect(owner, &orc);
  int width = rc.right - rc.left;
  int height = rc.bottom - rc.top;
  int x = orc.left + ((orc.right - orc.left) - width) / 2;
  int y = orc.top + ((orc.bottom - orc.top) - height) / 2;
  SetWindowPos(window, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

BOOL CALLBACK ThemeDialogChildren(HWND child, LPARAM) {
  SetWindowTheme(child, g_dark ? L"DarkMode_CFD" : nullptr, nullptr);
  return TRUE;
}

void SetDialogTheme(HWND hwnd) {
  BOOL dark = g_dark ? TRUE : FALSE;
  DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
  DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
  SetWindowTheme(hwnd, g_dark ? L"DarkMode_Explorer" : nullptr, nullptr);
  EnumChildWindows(hwnd, ThemeDialogChildren, 0);
}

void DrawDialogButton(const DRAWITEMSTRUCT* item) {
  HDC dc = item->hDC;
  RECT rc = item->rcItem;
  wchar_t text[128] = {0};
  GetWindowTextW(item->hwndItem, text, 127);
  const bool disabled = (item->itemState & ODS_DISABLED) != 0;
  const bool pressed = (item->itemState & ODS_SELECTED) != 0;
  const bool primary = item->CtlID == IDOK;
  const bool hover = !disabled && g_hover == item->hwndItem;

  FillRect(dc, &rc, g_bg_brush);
  COLORREF background = primary
                            ? (pressed ? RGB(36, 94, 214) : (hover ? RGB(70, 130, 245) : g_pal.accent))
                            : (pressed ? g_pal.pressed : (hover ? g_pal.hover : g_pal.card));
  HBRUSH brush = CreateSolidBrush(background);
  HPEN pen = CreatePen(PS_SOLID, 1, primary ? background : g_pal.border);
  HGDIOBJ old_brush = SelectObject(dc, brush);
  HGDIOBJ old_pen = SelectObject(dc, pen);
  RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, 12, 12);
  SelectObject(dc, old_pen);
  SelectObject(dc, old_brush);
  DeleteObject(brush);
  DeleteObject(pen);

  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, g_font);
  SetTextColor(dc, disabled ? g_pal.muted : (primary ? RGB(255, 255, 255) : g_pal.text));
  DrawTextW(dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  if ((item->itemState & ODS_FOCUS) != 0) DrawFocusRect(dc, &rc);
}

void DrawCheckbox(const DRAWITEMSTRUCT* item, bool checked) {
  HDC dc = item->hDC;
  RECT rc = item->rcItem;
  const bool disabled = (item->itemState & ODS_DISABLED) != 0;
  FillRect(dc, &rc, g_bg_brush);
  SetBkMode(dc, TRANSPARENT);

  RECT box{rc.left + 2, rc.top + ((rc.bottom - rc.top) - 16) / 2, rc.left + 18,
           rc.top + ((rc.bottom - rc.top) - 16) / 2 + 16};
  HBRUSH fill = CreateSolidBrush(checked ? g_pal.accent : g_pal.card);
  HPEN pen = CreatePen(PS_SOLID, 1, checked ? g_pal.accent : g_pal.border);
  HGDIOBJ old_brush = SelectObject(dc, fill);
  HGDIOBJ old_pen = SelectObject(dc, pen);
  RoundRect(dc, box.left, box.top, box.right, box.bottom, 6, 6);
  SelectObject(dc, old_pen);
  SelectObject(dc, old_brush);
  DeleteObject(fill);
  DeleteObject(pen);

  if (checked) {
    SelectObject(dc, g_icons);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT check_rc = box;
    DrawTextW(dc, L"\uE73E", -1, &check_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  wchar_t text[128] = {0};
  GetWindowTextW(item->hwndItem, text, 127);
  SelectObject(dc, g_font);
  SetTextColor(dc, disabled ? g_pal.muted : g_pal.text);
  RECT text_rc{rc.left + 24, rc.top, rc.right, rc.bottom};
  DrawTextW(dc, text, -1, &text_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  if ((item->itemState & ODS_FOCUS) != 0) DrawFocusRect(dc, &rc);
}

void CloseDialog(HWND hwnd) {
  HWND owner = GetWindow(hwnd, GW_OWNER);
  DestroyWindow(hwnd);
  if (owner != nullptr) PostMessageW(owner, WM_NULL, 0, 0);
}

HWND CreateFlatControl(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h) {
  HWND control = CreateWindowExW(0, L"BUTTON", text,
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, x, y, w, h,
                                 parent, (HMENU)(INT_PTR)id, g_hinst, nullptr);
  if (g_button_proc != nullptr) SetWindowLongPtrW(control, GWLP_WNDPROC, (LONG_PTR)ButtonProc);
  SendMessageW(control, WM_SETFONT, (WPARAM)g_font, TRUE);
  return control;
}

struct PromptState {
  std::wstring title;
  std::wstring label;
  std::wstring value;
  HWND edit = nullptr;
  bool ok = false;
};

LRESULT CALLBACK PromptProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  PromptState* state = reinterpret_cast<PromptState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  switch (msg) {
    case WM_CREATE: {
      CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lparam);
      state = reinterpret_cast<PromptState*>(cs->lpCreateParams);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)state);
      HWND label = CreateWindowExW(0, L"STATIC", state->label.c_str(), WS_CHILD | WS_VISIBLE,
                                   14, 14, 420, 34, hwnd, nullptr, g_hinst, nullptr);
      state->edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", state->value.c_str(),
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 14, 52,
                                    418, 24, hwnd, (HMENU)100, g_hinst, nullptr);
      CreateFlatControl(hwnd, IDOK, L"OK", 250, 92, 86, 28);
      CreateFlatControl(hwnd, IDCANCEL, L"Отмена", 344, 92, 86, 28);
      SendMessageW(label, WM_SETFONT, (WPARAM)g_font, TRUE);
      SendMessageW(state->edit, WM_SETFONT, (WPARAM)g_font, TRUE);
      return 0;
    }
    case WM_ERASEBKGND: {
      RECT rc;
      GetClientRect(hwnd, &rc);
      FillRect((HDC)wparam, &rc, g_bg_brush);
      return 1;
    }
    case WM_CTLCOLORSTATIC: {
      HDC dc = (HDC)wparam;
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, g_pal.text);
      return (LRESULT)g_bg_brush;
    }
    case WM_CTLCOLOREDIT: {
      HDC dc = (HDC)wparam;
      SetBkColor(dc, g_pal.card);
      SetTextColor(dc, g_pal.text);
      return (LRESULT)g_card_brush;
    }
    case WM_DRAWITEM: {
      DRAWITEMSTRUCT* item = reinterpret_cast<DRAWITEMSTRUCT*>(lparam);
      if (item->CtlType == ODT_BUTTON) {
        DrawDialogButton(item);
        return TRUE;
      }
      break;
    }
    case WM_COMMAND: {
      const int id = LOWORD(wparam);
      if (id == IDOK && HIWORD(wparam) == BN_CLICKED && state != nullptr) {
        wchar_t buf[32768] = {0};
        GetWindowTextW(state->edit, buf, 32767);
        state->value = buf;
        state->ok = true;
        CloseDialog(hwnd);
        return 0;
      }
      if (id == IDCANCEL && HIWORD(wparam) == BN_CLICKED) {
        CloseDialog(hwnd);
        return 0;
      }
      break;
    }

    case WM_CLOSE:
      CloseDialog(hwnd);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

bool PromptValue(HWND owner, const wchar_t* title, const wchar_t* label, std::wstring& value) {
  PromptState state;
  state.title = title;
  state.label = label;
  state.value = value;
  HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"SuperXPrompt", title,
                              WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                              462, 166, owner, nullptr, g_hinst, &state);
  if (hwnd == nullptr) return false;
  SetDialogTheme(hwnd);
  CenterWindow(hwnd, owner);
  EnableWindow(owner, FALSE);
  RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  ShowWindow(hwnd, SW_SHOW);
  RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  if (state.edit != nullptr) {
    SetFocus(state.edit);
    SendMessageW(state.edit, EM_SETSEL, 0, -1);
  }
  MSG msg;
  while (IsWindow(hwnd) && GetMessageW(&msg, nullptr, 0, 0)) {
    if (!IsDialogMessageW(hwnd, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  EnableWindow(owner, TRUE);
  SetForegroundWindow(owner);
  value = state.value;
  return state.ok;
}

struct SettingsState {
  Settings* settings = nullptr;
  HWND exe = nullptr;
  HWND outdir = nullptr;
  int layout_index = 0;
  HWND sparse = nullptr;
  HWND check = nullptr;
  HWND save = nullptr;
  int theme_index = 0;
  bool sparse_on = false;
  bool check_on = false;
  bool save_on = false;
  bool ok = false;
};

LRESULT CALLBACK SettingsProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  SettingsState* state = reinterpret_cast<SettingsState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  switch (msg) {
    case WM_CREATE: {
      CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lparam);
      state = reinterpret_cast<SettingsState*>(cs->lpCreateParams);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)state);
      auto label = [&](const wchar_t* text, int x, int y, int w) {
        HWND h = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, x, y, w, 18, hwnd,
                                 nullptr, g_hinst, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
      };
      label(L"Путь к superx.exe:", 14, 14, 300);
      state->exe = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", ToRelative(state->settings->exe).c_str(),
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 14, 34,
                                   410, 24, hwnd, (HMENU)2001, g_hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"…", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 432, 34, 44, 24,
                      hwnd, (HMENU)2002, g_hinst, nullptr);
      label(L"Каталог для результатов:", 14, 72, 300);
      state->outdir = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", ToRelative(state->settings->outdir).c_str(),
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 14, 92,
                                      410, 24, hwnd, (HMENU)2003, g_hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"…", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 432, 92, 44, 24,
                      hwnd, (HMENU)2004, g_hinst, nullptr);
      label(L"Раскладка при сборке:", 14, 132, 200);
      state->layout_index = state->settings->layout == L"auto" ? 1 : 0;
      CreateFlatControl(hwnd, 2005, state->layout_index == 1 ? L"auto" : L"exact", 170, 128, 130,
                        26);
      state->sparse = CreateFlatControl(hwnd, 2006, L"Собирать sparse", 14, 166, 150, 22);
      state->check = CreateFlatControl(hwnd, 2007, L"Сверять образы", 180, 166, 150, 22);
      state->save = CreateFlatControl(hwnd, 2008, L"Сохранять лог", 340, 166, 150, 22);
      state->sparse_on = state->settings->sparse;
      state->check_on = state->settings->check_images;
      state->save_on = state->settings->save_log;
      label(L"Тема интерфейса:", 14, 200, 150);
      state->theme_index = state->settings->theme == L"dark"
                               ? 2
                               : (state->settings->theme == L"light" ? 1 : 0);
      CreateFlatControl(hwnd, 2009,
                        state->theme_index == 2
                            ? L"Тёмная"
                            : (state->theme_index == 1 ? L"Светлая" : L"Системная"),
                        170, 196, 130, 26);
      CreateFlatControl(hwnd, IDOK, L"OK", 286, 262, 92, 30);
      CreateFlatControl(hwnd, IDCANCEL, L"Отмена", 386, 262, 92, 30);
      for (HWND child : {state->exe, state->outdir}) {
        SendMessageW(child, WM_SETFONT, (WPARAM)g_font, TRUE);
      }
      return 0;
    }
    case WM_ERASEBKGND: {
      RECT rc;
      GetClientRect(hwnd, &rc);
      FillRect((HDC)wparam, &rc, g_bg_brush);
      return 1;
    }
    case WM_CTLCOLORSTATIC: {
      HDC dc = (HDC)wparam;
      HWND control = (HWND)lparam;
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, g_pal.text);
      return (LRESULT)g_bg_brush;
    }
    case WM_CTLCOLOREDIT: {
      HDC dc = (HDC)wparam;
      SetBkColor(dc, g_pal.card);
      SetTextColor(dc, g_pal.text);
      return (LRESULT)g_card_brush;
    }
    case WM_CTLCOLORLISTBOX: {
      HDC dc = (HDC)wparam;
      SetBkColor(dc, g_pal.card);
      SetTextColor(dc, g_pal.text);
      return (LRESULT)g_card_brush;
    }
    case WM_DRAWITEM: {
      DRAWITEMSTRUCT* item = reinterpret_cast<DRAWITEMSTRUCT*>(lparam);
      if (item->CtlType == ODT_BUTTON) {
        if (item->CtlID >= 2006 && item->CtlID <= 2008) {
          bool checked = false;
          if (state != nullptr) {
            checked = item->CtlID == 2006
                          ? state->sparse_on
                          : (item->CtlID == 2007 ? state->check_on : state->save_on);
          }
          DrawCheckbox(item, checked);
        } else {
          DrawDialogButton(item);
        }
        return TRUE;
      }
      break;
    }
    case WM_COMMAND: {
      const int id = LOWORD(wparam);
      if (id == 2005 || id == 2009) {
        RECT rc{};
        GetWindowRect(reinterpret_cast<HWND>(lparam), &rc);
        HMENU menu = CreatePopupMenu();
        if (id == 2005) {
          AppendMenuW(menu, MF_STRING, 1, L"exact");
          AppendMenuW(menu, MF_STRING, 2, L"auto");
        } else {
          AppendMenuW(menu, MF_STRING, 1, L"Системная");
          AppendMenuW(menu, MF_STRING, 2, L"Светлая");
          AppendMenuW(menu, MF_STRING, 3, L"Тёмная");
        }
        const int choice = static_cast<int>(TrackPopupMenu(
            menu, TPM_RETURNCMD | TPM_TOPALIGN | TPM_LEFTALIGN, rc.left, rc.bottom, 0, hwnd,
            nullptr));
        DestroyMenu(menu);
        if (choice > 0) {
          HWND button = reinterpret_cast<HWND>(lparam);
          if (id == 2005) {
            state->layout_index = choice - 1;
            SetWindowTextW(button, state->layout_index == 1 ? L"auto" : L"exact");
          } else {
            state->theme_index = choice - 1;
            SetWindowTextW(button, state->theme_index == 2
                                       ? L"Тёмная"
                                       : (state->theme_index == 1 ? L"Светлая" : L"Системная"));
          }
          InvalidateRect(button, nullptr, TRUE);
        }
        return 0;
      }
      if (id >= 2006 && id <= 2008) {
        bool* flag = id == 2006 ? &state->sparse_on
                                : (id == 2007 ? &state->check_on : &state->save_on);
        *flag = !*flag;
        InvalidateRect((HWND)lparam, nullptr, TRUE);
        return 0;
      }
      if (id == 2002) {
        std::wstring path;
        if (OpenFileDialog(hwnd, L"superx.exe\0superx.exe\0Все файлы\0*.*\0\0", nullptr, path)) {
          SetWindowTextW(state->exe, ToRelative(path).c_str());
        }
        return 0;
      }
      if (id == 2004) {
        std::wstring path;
        if (PickFolder(hwnd, path)) SetWindowTextW(state->outdir, ToRelative(path).c_str());
        return 0;
      }
      if (id == IDOK) {
        wchar_t buf[32768] = {0};
        GetWindowTextW(state->exe, buf, 32767);
        state->settings->exe = ToAbsolute(buf);
        GetWindowTextW(state->outdir, buf, 32767);
        state->settings->outdir = ToAbsolute(buf);
        state->settings->layout = state->layout_index == 1 ? L"auto" : L"exact";
        state->settings->sparse = state->sparse_on;
        state->settings->check_images = state->check_on;
        state->settings->save_log = state->save_on;
        state->settings->theme =
            state->theme_index == 2 ? L"dark" : (state->theme_index == 1 ? L"light" : L"system");
        state->ok = true;
        CloseDialog(hwnd);
        return 0;
      }
      if (id == IDCANCEL && HIWORD(wparam) == BN_CLICKED) {
        CloseDialog(hwnd);
        return 0;
      }
      break;
    }

    case WM_CLOSE:
      CloseDialog(hwnd);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

bool ShowSettingsDialog(HWND owner) {
  SettingsState state;
  state.settings = &g_settings;
  HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"SuperXSettings", L"Настройки superX",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                              500, 340, owner, nullptr, g_hinst, &state);
  if (hwnd == nullptr) return false;
  SetDialogTheme(hwnd);
  CenterWindow(hwnd, owner);
  EnableWindow(owner, FALSE);
  RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  ShowWindow(hwnd, SW_SHOW);
  RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  MSG msg;
  while (IsWindow(hwnd) && GetMessageW(&msg, nullptr, 0, 0)) {
    if (!IsDialogMessageW(hwnd, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  EnableWindow(owner, TRUE);
  SetForegroundWindow(owner);
  if (state.ok) {
    SaveSettings();
    ApplyTheme();
  }
  return state.ok;
}

std::wstring HumanBytes(unsigned long long bytes) {
  const wchar_t* units[] = {L"Б", L"КиБ", L"МиБ", L"ГиБ", L"ТиБ"};
  double value = (double)bytes;
  int unit = 0;
  while (value >= 1024.0 && unit < 4) {
    value /= 1024.0;
    ++unit;
  }
  if (unit == 0) return std::to_wstring(bytes) + L" " + units[0];
  wchar_t buf[32];
  std::swprintf(buf, 32, L"%.1f", value);
  return std::wstring(buf) + L" " + units[unit];
}

std::wstring AttrText(unsigned attrs) {
  std::wstring text;
  auto add = [&](const wchar_t* part) {
    if (!text.empty()) text += L", ";
    text += part;
  };
  add((attrs & 1u) != 0 ? L"ro" : L"rw");
  if ((attrs & 2u) != 0) add(L"suffix");
  if ((attrs & 4u) != 0) add(L"updated");
  if ((attrs & 8u) != 0) add(L"disabled");
  return text;
}

void FillTable() {
  if (g_table == nullptr) return;
  SendMessageW(g_table, WM_SETREDRAW, FALSE, 0);
  ListView_DeleteAllItems(g_table);
  for (size_t i = 0; i < g_rows.size(); ++i) {
    const PartRow& row = g_rows[i];
    LVITEMW item{};
    item.mask = LVIF_TEXT;
    item.iItem = (int)i;
    item.pszText = const_cast<wchar_t*>(row.name.c_str());
    const int index = ListView_InsertItem(g_table, &item);
    ListView_SetItemText(g_table, index, 1, const_cast<wchar_t*>(row.group.c_str()));
    ListView_SetItemText(g_table, index, 2, const_cast<wchar_t*>(row.size.c_str()));
    ListView_SetItemText(g_table, index, 3, const_cast<wchar_t*>(row.attrs.c_str()));
    ListView_SetItemText(g_table, index, 4, const_cast<wchar_t*>(row.extents.c_str()));
  }
  SendMessageW(g_table, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(g_table, nullptr, TRUE);
}

std::vector<std::wstring> SplitTabs(const std::wstring& line) {
  std::vector<std::wstring> fields;
  size_t start = 0;
  while (true) {
    size_t pos = line.find(L'\t', start);
    if (pos == std::wstring::npos) {
      fields.push_back(line.substr(start));
      break;
    }
    fields.push_back(line.substr(start, pos - start));
    start = pos + 1;
  }
  return fields;
}

void ParseTsv(const std::wstring& text) {
  g_rows.clear();
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t nl = text.find(L'\n', pos);
    std::wstring line =
        (nl == std::wstring::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
    pos = (nl == std::wstring::npos) ? text.size() + 1 : nl + 1;
    if (!line.empty() && line.back() == L'\r') line.pop_back();
    if (line.rfind(L"@partition\t", 0) != 0) continue;
    const std::vector<std::wstring> f = SplitTabs(line);
    if (f.size() < 6) continue;
    PartRow row;
    row.name = f[1];
    row.group = f[2];
    unsigned long long bytes = 0;
    std::swscanf(f[3].c_str(), L"%llu", &bytes);
    row.size = HumanBytes(bytes);
    unsigned attrs = 0;
    std::swscanf(f[4].c_str(), L"%u", &attrs);
    row.attrs = AttrText(attrs);
    row.extents = f[5];
    g_rows.push_back(row);
  }
  FillTable();
}

bool EnsureImage() {
  if (!g_image.empty() && FileExistsW(g_image)) return true;
  std::wstring path;
  if (!OpenFileDialog(g_hwnd, L"Образы super (*.img)\0*.img\0Все файлы\0*.*\0\0", L"img", path)) {
    return false;
  }
  g_image = ToAbsolute(path);
  if (g_path != nullptr) SetWindowTextW(g_path, ToRelative(g_image).c_str());
  return true;
}

bool EnsureProject() {
  if (!g_project.empty() && FileExistsW(g_project)) return true;
  std::wstring path;
  if (!OpenFileDialog(g_hwnd, L"Проект superx (*.txt)\0*.txt\0Все файлы\0*.*\0\0", L"txt", path)) {
    return false;
  }
  g_project = path;
  return true;
}

bool EndsWithDigits(const std::wstring& path) {
  size_t dot = path.find_last_of(L'.');
  if (dot == std::wstring::npos || dot + 1 >= path.size()) return false;
  for (size_t i = dot + 1; i < path.size(); ++i) {
    if (path[i] < L'0' || path[i] > L'9') return false;
  }
  return true;
}

std::wstring StripPartSuffix(const std::wstring& path) {
  size_t dot = path.find_last_of(L'.');
  if (dot == std::wstring::npos) return path;
  return path.substr(0, dot);
}

bool LooksLikeProject(const std::wstring& path) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  char buf[512] = {0};
  DWORD got = 0;
  ReadFile(file, buf, sizeof(buf) - 1, &got, nullptr);
  CloseHandle(file);
  return std::string(buf, got).find("superx-project") != std::string::npos;
}

void OpenImagePath(const std::wstring& path) {
  g_image = ToAbsolute(path);
  SetWindowTextW(g_path, ToRelative(g_image).c_str());
  SetStatus(L"Чтение разделов…");
  StartCommand(MakeArgs({L"dump", g_image, L"--tsv"}), L"Чтение разделов…", true);
}

void RunDump() {
  StartCommand(MakeArgs({L"dump", g_image}), L"Чтение образа…");
}

void OnOpenImage() {
  std::wstring path = g_image;
  if (!OpenFileDialog(g_hwnd, L"Образы super (*.img)\0*.img\0Все файлы\0*.*\0\0", L"img", path)) {
    return;
  }
  OpenImagePath(path);
}

void OnOpenProject() {
  std::wstring path = g_project;
  if (!OpenFileDialog(g_hwnd, L"Проект superx (*.txt)\0*.txt\0Все файлы\0*.*\0\0", L"txt", path)) {
    return;
  }
  g_project = path;
  SetStatus(L"Проект: " + g_project);
  AppendLog(L"проект: " + g_project);
}

void OnInfo() {
  if (!EnsureImage()) return;
  RunDump();
}

void OnUnpack() {
  if (!EnsureImage()) return;
  std::wstring dir = g_settings.outdir;
  if (!PickFolder(g_hwnd, dir)) return;
  g_settings.outdir = dir;
  SaveSettings();
  g_project = dir + L"\\super.project.txt";
  g_pending_folder = dir;
  StartCommand(MakeArgs({L"unpack", g_image, L"-o", dir, L"--force"}), L"Распаковка образа…");
}

void OnMake() {
  if (!EnsureProject()) return;
  std::wstring out =
      g_settings.outdir.empty() ? std::wstring() : g_settings.outdir + L"\\super.img";
  if (!SaveFileDialog(g_hwnd, L"Образ (*.img)\0*.img\0Все файлы\0*.*\0\0", L"img", out, out)) {
    return;
  }
  std::vector<std::wstring> args = {L"make", g_project, L"-o", out, L"--layout", g_settings.layout,
                                    L"--force"};
  if (g_settings.sparse) args.push_back(L"--sparse");
  if (g_settings.check_images) args.push_back(L"--check-images");
  StartCommand(args, L"Сборка образа…");
}

void OnVerify() {
  if (!EnsureImage()) return;
  std::vector<std::wstring> args = {L"verify", g_image};
  if (!g_project.empty() && FileExistsW(g_project)) {
    args.push_back(L"--project");
    args.push_back(g_project);
  }
  StartCommand(args, L"Проверка образа…");
}

void OnExtract(std::wstring name = L"") {
  if (!EnsureImage()) return;
  if (!PromptValue(g_hwnd, L"Извлечь раздел", L"Имя раздела (например, system_a):", name)) return;
  if (name.empty()) return;
  std::wstring out;
  std::wstring initial = g_settings.outdir.empty() ? name + L".img"
                                                   : g_settings.outdir + L"\\" + name + L".img";
  if (!SaveFileDialog(g_hwnd, L"Образ раздела (*.img)\0*.img\0Все файлы\0*.*\0\0", L"img",
                      initial, out)) {
    return;
  }
  StartCommand(MakeArgs({L"extract", g_image, name, L"-o", out, L"--force"}),
               L"Извлечение раздела…");
}

void OnJoin(const std::wstring& first_part = L"") {
  std::wstring part = first_part;
  if (part.empty() &&
      !OpenFileDialog(g_hwnd, L"Часть образа (*.0;*.1;…)\0*.*\0Все файлы\0*.*\0\0", nullptr, part)) {
    return;
  }
  std::wstring out = StripPartSuffix(part) + L".img";
  if (!SaveFileDialog(g_hwnd, L"Образ (*.img)\0*.img\0Все файлы\0*.*\0\0", L"img", out, out)) return;
  StartCommand(MakeArgs({L"join", part, L"-o", out, L"--force"}), L"Склейка частей…");
}

void OnSplit() {
  if (!EnsureImage()) return;
  std::wstring size = L"2G";
  if (!PromptValue(g_hwnd, L"Разрезать образ", L"Размер части (2G, 512M, байты):", size)) return;
  if (size.empty()) return;
  std::wstring prefix = g_image;
  if (!SaveFileDialog(g_hwnd, L"Префикс частей (*.img)\0*.img\0Все файлы\0*.*\0\0", nullptr,
                      g_image, prefix)) {
    return;
  }
  StartCommand(MakeArgs({L"split", g_image, L"-o", prefix, L"--part-size", size, L"--force"}),
               L"Нарезка образа…");
}

void OnRemove() {
  if (!EnsureProject()) return;
  std::wstring name;
  if (!PromptValue(g_hwnd, L"Удалить раздел", L"Имя раздела для удаления:", name)) return;
  if (name.empty()) return;
  StartCommand(MakeArgs({L"remove", g_project, name}), L"Удаление раздела…");
}

void OnDoctor() {
  std::wstring dir = g_settings.outdir.empty() ? L"." : g_settings.outdir;
  StartCommand(MakeArgs({L"doctor", dir}), L"Проверка окружения…");
}

void OnRefresh() {
  if (!EnsureProject()) return;
  StartCommand(MakeArgs({L"refresh", g_project}), L"Пересчёт хешей…");
}

void OnSettings() {
  if (ShowSettingsDialog(g_hwnd)) {
    SetStatus(g_settings.exe.empty() ? L"superx.exe не найден" : L"superx: " + ToRelative(g_settings.exe));
  }
}

void OnHelp() {
  std::wstring chm = ExeDir() + L"\\superx.chm";
  if (!FileExistsW(chm)) chm = ExeDir() + L"\\superx\\superx.chm";
  if (FileExistsW(chm)) {
    ShellExecuteW(g_hwnd, L"open", chm.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  } else {
    MessageBoxW(g_hwnd, L"Файл справки superx.chm не найден рядом с программой.", kAppName,
                MB_ICONINFORMATION);
  }
}

LRESULT CALLBACK AboutProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  switch (msg) {
    case WM_CREATE:
      CreateFlatControl(hwnd, IDOK, L"OK", 284, 156, 96, 30);
      return 0;
    case WM_ERASEBKGND: {
      RECT rc;
      GetClientRect(hwnd, &rc);
      FillRect((HDC)wparam, &rc, g_bg_brush);
      return 1;
    }
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd, &ps);
      RECT rc;
      GetClientRect(hwnd, &rc);
      FillRect(dc, &rc, g_bg_brush);
      SetBkMode(dc, TRANSPARENT);

      RECT title{20, 16, rc.right - 20, 48};
      SelectObject(dc, g_title);
      SetTextColor(dc, g_pal.text);
      DrawTextW(dc, kAppName, -1, &title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

      const std::wstring version = std::wstring(L"версия ") + kAppVersion;
      RECT version_rc{20, 48, rc.right - 20, 70};
      SelectObject(dc, g_font);
      SetTextColor(dc, g_pal.accent);
      DrawTextW(dc, version.c_str(), -1, &version_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

      RECT body{20, 78, rc.right - 20, 140};
      SetTextColor(dc, g_pal.muted);
      DrawTextW(dc, L"Графическая оболочка для superx:\nсборка и разборка образов super.img.",
                -1, &body, DT_LEFT | DT_TOP | DT_WORDBREAK);

      RECT foot{20, 140, rc.right - 20, 158};
      SelectObject(dc, g_font_small);
      DrawTextW(dc, L"Лицензия MIT · CryptoNickSoft", -1, &foot, DT_LEFT | DT_SINGLELINE);

      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_DRAWITEM: {
      DRAWITEMSTRUCT* item = reinterpret_cast<DRAWITEMSTRUCT*>(lparam);
      if (item->CtlType == ODT_BUTTON) {
        DrawDialogButton(item);
        return TRUE;
      }
      break;
    }
    case WM_COMMAND:
      if (LOWORD(wparam) == IDOK && HIWORD(wparam) == BN_CLICKED) {
        CloseDialog(hwnd);
        return 0;
      }
      break;
    case WM_CLOSE:
      CloseDialog(hwnd);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

void ShowAboutDialog(HWND owner) {
  HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"SuperXAbout", L"О программе",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                              400, 230, owner, nullptr, g_hinst, nullptr);
  if (hwnd == nullptr) return;
  SetDialogTheme(hwnd);
  CenterWindow(hwnd, owner);
  EnableWindow(owner, FALSE);
  RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  ShowWindow(hwnd, SW_SHOW);
  RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  MSG msg;
  while (IsWindow(hwnd) && GetMessageW(&msg, nullptr, 0, 0)) {
    if (!IsDialogMessageW(hwnd, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  EnableWindow(owner, TRUE);
  SetForegroundWindow(owner);
}

void OnAbout() {
  ShowAboutDialog(g_hwnd);
}

void OnDrop(HDROP drop) {
  const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
  std::vector<std::wstring> files;
  for (UINT i = 0; i < count; ++i) {
    const UINT len = DragQueryFileW(drop, i, nullptr, 0);
    std::wstring path((size_t)len + 1, L'\0');
    DragQueryFileW(drop, i, &path[0], len + 1);
    path.resize(len);
    files.push_back(path);
  }
  DragFinish(drop);
  if (files.empty()) return;

  if (files.size() > 1) {
    bool all_parts = true;
    for (const auto& file : files) {
      if (!EndsWithDigits(file)) {
        all_parts = false;
        break;
      }
    }
    if (all_parts) {
      OnJoin(files.front());
      return;
    }
  }

  const std::wstring& first = files.front();
  if (EndsWithDigits(first) && files.size() == 1) {
    OnJoin(first);
    return;
  }
  if (DirExistsW(first)) {
    g_settings.outdir = first;
    SaveSettings();
    SetStatus(L"Каталог результатов: " + first);
    return;
  }
  if (LooksLikeProject(first)) {
    g_project = first;
    SetStatus(L"Проект: " + g_project);
    AppendLog(L"проект: " + g_project);
    if (MessageBoxW(g_hwnd, L"Собрать образ из этого проекта?", kAppName,
                    MB_YESNO | MB_ICONQUESTION) == IDYES) {
      OnMake();
    }
    return;
  }
  OpenImagePath(first);
}

LRESULT CALLBACK ButtonProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  if (g_button_proc == nullptr) return DefWindowProcW(hwnd, msg, wparam, lparam);
  switch (msg) {
    case WM_MOUSEMOVE:
      if (g_hover != hwnd) {
        g_hover = hwnd;
        InvalidateRect(hwnd, nullptr, TRUE);
      }
      {
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = hwnd;
        TrackMouseEvent(&track);
      }
      break;
    case WM_MOUSELEAVE:
      if (g_hover == hwnd) {
        g_hover = nullptr;
        InvalidateRect(hwnd, nullptr, TRUE);
      }
      break;
    case WM_ENABLE:
      InvalidateRect(hwnd, nullptr, TRUE);
      break;
    case WM_ERASEBKGND:
      return 1;
  }
  return CallWindowProcW(g_button_proc, hwnd, msg, wparam, lparam);
}

void DrawRounded(HDC dc, const RECT& rc, int radius, HBRUSH brush, HPEN pen) {
  HGDIOBJ old_brush = SelectObject(dc, brush);
  HGDIOBJ old_pen = SelectObject(dc, pen != nullptr ? pen : GetStockObject(NULL_PEN));
  RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, radius * 2, radius * 2);
  SelectObject(dc, old_pen);
  SelectObject(dc, old_brush);
}

void DrawSidebarButton(const DRAWITEMSTRUCT* item) {
  HDC dc = item->hDC;
  RECT rc = item->rcItem;
  wchar_t text[128] = {0};
  GetWindowTextW(item->hwndItem, text, 127);
  const bool disabled = (item->itemState & ODS_DISABLED) != 0;
  const bool pressed = (item->itemState & ODS_SELECTED) != 0;
  const bool hover = !disabled && g_hover == item->hwndItem;

  FillRect(dc, &rc, g_card_brush);
  HBRUSH background = CreateSolidBrush(pressed ? g_pal.pressed : (hover ? g_pal.hover : g_pal.card));
  DrawRounded(dc, rc, 8, background, nullptr);
  DeleteObject(background);

  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, g_icons);
  SetTextColor(dc, disabled ? g_pal.muted : g_pal.accent);
  RECT icon_rc{rc.left + 12, rc.top, rc.left + 40, rc.bottom};
  DrawTextW(dc, GlyphFor((int)item->CtlID), -1, &icon_rc,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  SelectObject(dc, g_font);
  SetTextColor(dc, disabled ? g_pal.muted : g_pal.text);
  RECT text_rc{rc.left + 44, rc.top, rc.right - 10, rc.bottom};
  DrawTextW(dc, text, -1, &text_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

  if ((item->itemState & ODS_FOCUS) != 0) DrawFocusRect(dc, &rc);
}

HWND CreateSidebarButton(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h) {
  HWND button = CreateWindowExW(0, L"BUTTON", text,
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, x, y, w, h,
                                parent, (HMENU)(INT_PTR)id, g_hinst, nullptr);
  if (g_button_proc == nullptr) {
    g_button_proc = (WNDPROC)GetWindowLongPtrW(button, GWLP_WNDPROC);
  }
  SetWindowLongPtrW(button, GWLP_WNDPROC, (LONG_PTR)ButtonProc);
  SendMessageW(button, WM_SETFONT, (WPARAM)g_font, TRUE);
  g_buttons.push_back(button);
  return button;
}

LRESULT CALLBACK HeaderProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  if (msg == WM_ERASEBKGND) return 1;
  if (msg == WM_PAINT) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    FillRect(dc, &rc, g_card_brush);
    SelectObject(dc, g_font_bold);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, g_pal.muted);
    const int count = Header_GetItemCount(hwnd);
    for (int i = 0; i < count; ++i) {
      RECT item_rc;
      if (Header_GetItemRect(hwnd, i, &item_rc) == FALSE) continue;
      wchar_t text[256] = {0};
      HDITEMW item{};
      item.mask = HDI_TEXT | HDI_FORMAT;
      item.pszText = text;
      item.cchTextMax = 256;
      Header_GetItem(hwnd, i, &item);
      RECT text_rc = item_rc;
      text_rc.left += 8;
      text_rc.right -= 8;
      UINT format = DT_SINGLELINE | DT_VCENTER;
      format |= (item.fmt & HDF_RIGHT) != 0 ? DT_RIGHT : DT_LEFT;
      DrawTextW(dc, text, -1, &text_rc, format);
      RECT separator{item_rc.right - 1, item_rc.top + 6, item_rc.right, item_rc.bottom - 6};
      if (separator.right > separator.left) FillRect(dc, &separator, g_border_brush);
    }
    RECT line{0, rc.bottom - 1, rc.right, rc.bottom};
    FillRect(dc, &line, g_border_brush);
    EndPaint(hwnd, &ps);
    return 0;
  }
  return CallWindowProcW(g_header_proc, hwnd, msg, wparam, lparam);
}

void CreateControls(HWND hwnd) {
  struct Def {
    int id;
    const wchar_t* text;
  };
  const Def actions[] = {
      {ID_OPEN_IMAGE, L"Открыть образ"},
      {ID_INFO, L"Информация"},
      {ID_UNPACK, L"Распаковать"},
      {ID_MAKE, L"Собрать образ"},
      {ID_VERIFY, L"Проверить"},
      {ID_EXTRACT, L"Извлечь раздел"},
      {ID_JOIN, L"Склеить части"},
      {ID_SPLIT, L"Разрезать"},
      {ID_REMOVE, L"Удалить раздел"},
      {ID_DOCTOR, L"Проверка диска"},
      {ID_REFRESH, L"Пересчитать хеши"}};
  int y = kMenuBar + 54;
  for (const auto& def : actions) {
    CreateSidebarButton(hwnd, def.id, def.text, 12, y, kSidebar - 24, 34);
    y += 40;
  }

  g_cancel = CreateSidebarButton(hwnd, ID_CANCEL, L"Остановить", 12, y + 8, kSidebar - 24, 34);

  CreateSidebarButton(hwnd, ID_SETTINGS, L"Настройки", 12, kMenuBar + 620, kSidebar - 24, 34);
  CreateSidebarButton(hwnd, ID_HELP, L"Справка", 12, kMenuBar + 660, kSidebar - 24, 34);
  CreateSidebarButton(hwnd, ID_ABOUT, L"О программе", 12, kMenuBar + 700, kSidebar - 24, 34);
  EnableWindow(g_cancel, FALSE);

  g_path = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_PATHELLIPSIS,
                           kSidebar + 16, kMenuBar + 10, 400, 20, hwnd, nullptr, g_hinst, nullptr);
  SendMessageW(g_path, WM_SETFONT, (WPARAM)g_font_small, TRUE);

  g_table = CreateWindowExW(0, WC_LISTVIEWW, L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL |
                                LVS_SHOWSELALWAYS,
                            kSidebar + 16, kMenuBar + 64, 400, 214, hwnd, (HMENU)3001, g_hinst, nullptr);
  ListView_SetExtendedListViewStyle(g_table, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
  ListView_SetBkColor(g_table, g_pal.card);
  ListView_SetTextBkColor(g_table, g_pal.card);
  ListView_SetTextColor(g_table, g_pal.text);
  SendMessageW(g_table, WM_SETFONT, (WPARAM)g_font, TRUE);
  struct Column {
    const wchar_t* title;
    int width;
    int format;
  };
  const Column columns[] = {{L"Раздел", 240, LVCFMT_LEFT},
                            {L"Группа", 110, LVCFMT_LEFT},
                            {L"Размер", 110, LVCFMT_RIGHT},
                            {L"Атрибуты", 120, LVCFMT_LEFT},
                            {L"Extents", 80, LVCFMT_RIGHT}};
  for (int i = 0; i < 5; ++i) {
    LVCOLUMNW column{};
    column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    column.pszText = const_cast<wchar_t*>(columns[i].title);
    column.cx = columns[i].width;
    column.fmt = columns[i].format;
    ListView_InsertColumn(g_table, i, &column);
  }
  HWND header = ListView_GetHeader(g_table);
  if (header != nullptr) {
    SendMessageW(header, WM_SETFONT, (WPARAM)g_font_bold, TRUE);
    g_header_proc = (WNDPROC)GetWindowLongPtrW(header, GWLP_WNDPROC);
    SetWindowLongPtrW(header, GWLP_WNDPROC, (LONG_PTR)HeaderProc);
  }

  g_log = CreateWindowExW(0, L"EDIT", L"",
                          WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                              ES_AUTOVSCROLL | ES_NOHIDESEL,
                          kSidebar + 16, kMenuBar + 322, 400, 300, hwnd, (HMENU)3002, g_hinst, nullptr);
  SendMessageW(g_log, WM_SETFONT, (WPARAM)g_mono, TRUE);

  g_status = CreateWindowExW(0, L"STATIC", L"Готов", WS_CHILD | WS_VISIBLE, kSidebar + 16, kMenuBar + 500,
                             400, 20, hwnd, nullptr, g_hinst, nullptr);
  SendMessageW(g_status, WM_SETFONT, (WPARAM)g_font_small, TRUE);
}

void LayoutChildren(HWND hwnd, int width, int height) {
  if (g_path) MoveWindow(g_path, kSidebar + 16, kMenuBar + 10, width - kSidebar - 32, 20, TRUE);
  const int table_width = width - kSidebar - 32;
  if (g_table) MoveWindow(g_table, kSidebar + 16, kMenuBar + 64, table_width, 214, TRUE);
  if (g_log) MoveWindow(g_log, kSidebar + 16, kMenuBar + 322, table_width, height - kMenuBar - 322 - 64, TRUE);
  if (g_status) MoveWindow(g_status, kSidebar + 16, height - 30, table_width, 20, TRUE);

  if (g_table) {
    const int fixed = 110 + 110 + 120 + 80;
    int name_width = table_width - fixed - 4;
    if (name_width < 160) name_width = 160;
    ListView_SetColumnWidth(g_table, 0, name_width);
  }

  HWND settings = GetDlgItem(hwnd, ID_SETTINGS);
  HWND help = GetDlgItem(hwnd, ID_HELP);
  HWND about = GetDlgItem(hwnd, ID_ABOUT);
  const int base = height - 3 * 40 - 10;
  if (settings) MoveWindow(settings, 12, base, kSidebar - 24, 34, TRUE);
  if (help) MoveWindow(help, 12, base + 40, kSidebar - 24, 34, TRUE);
  if (about) MoveWindow(about, 12, base + 80, kSidebar - 24, 34, TRUE);
}

void PaintWindow(HWND hwnd) {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(hwnd, &ps);
  RECT rc;
  GetClientRect(hwnd, &rc);

  FillRect(dc, &rc, g_bg_brush);
  RECT sidebar{0, kMenuBar, kSidebar, rc.bottom};
  FillRect(dc, &sidebar, g_card_brush);
  RECT line{kSidebar - 1, kMenuBar, kSidebar, rc.bottom};
  FillRect(dc, &line, g_border_brush);

  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, g_title);
  SetTextColor(dc, g_pal.accent);
  RECT title{18, kMenuBar + 10, kSidebar - 18, kMenuBar + 44};
  DrawTextW(dc, L"superX", -1, &title, DT_LEFT | DT_SINGLELINE);

  SelectObject(dc, g_font_small);
  SetTextColor(dc, g_pal.muted);
  RECT subtitle{18, kMenuBar + 42, kSidebar - 18, kMenuBar + 60};
  DrawTextW(dc, L"сборка super.img", -1, &subtitle, DT_LEFT | DT_SINGLELINE);

  RECT table_card{kSidebar + 8, kMenuBar + 36, rc.right - 8, kMenuBar + 36 + 250};
  DrawRounded(dc, table_card, 12, g_card_brush, g_border_pen);
  RECT log_card{kSidebar + 8, kMenuBar + 294, rc.right - 8, rc.bottom - 56};
  DrawRounded(dc, log_card, 12, g_card_brush, g_border_pen);

  SelectObject(dc, g_font_bold);
  SetTextColor(dc, g_pal.text);
  RECT table_caption{kSidebar + 16, kMenuBar + 42, rc.right - 24, kMenuBar + 62};
  DrawTextW(dc, L"Разделы", -1, &table_caption, DT_LEFT | DT_SINGLELINE);
  RECT log_caption{kSidebar + 16, kMenuBar + 300, rc.right - 24, kMenuBar + 320};
  DrawTextW(dc, L"Журнал", -1, &log_caption, DT_LEFT | DT_SINGLELINE);

  RECT track{kSidebar + 16, rc.bottom - 46, rc.right - 24, rc.bottom - 40};
  if (track.right > track.left) {
    DrawRounded(dc, track, 3, CreateSolidBrush(g_pal.track), nullptr);
    if (g_percent > 0) {
      RECT fill = track;
      fill.right = track.left + (track.right - track.left) * g_percent / 100;
      HBRUSH accent = CreateSolidBrush(g_pal.accent);
      DrawRounded(dc, fill, 3, accent, nullptr);
      DeleteObject(accent);
    }
  }

  PaintMenuBar(dc, rc.right);

  EndPaint(hwnd, &ps);
}

void BuildMenu() {
  if (g_menu != nullptr) DestroyMenu(g_menu);
  g_menu = CreateMenu();
  HMENU file = CreatePopupMenu();
  AppendMenuW(file, MF_STRING, ID_OPEN_IMAGE, L"Открыть образ…");
  AppendMenuW(file, MF_STRING, ID_OPEN_PROJECT, L"Открыть проект…");
  AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(file, MF_STRING, ID_EXIT, L"Выход");
  AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)file, L"Файл");

  HMENU actions = CreatePopupMenu();
  AppendMenuW(actions, MF_STRING, ID_INFO, L"Информация");
  AppendMenuW(actions, MF_STRING, ID_UNPACK, L"Распаковать…");
  AppendMenuW(actions, MF_STRING, ID_MAKE, L"Собрать…");
  AppendMenuW(actions, MF_STRING, ID_VERIFY, L"Проверить…");
  AppendMenuW(actions, MF_STRING, ID_EXTRACT, L"Извлечь раздел…");
  AppendMenuW(actions, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(actions, MF_STRING, ID_JOIN, L"Склеить части…");
  AppendMenuW(actions, MF_STRING, ID_SPLIT, L"Разрезать…");
  AppendMenuW(actions, MF_STRING, ID_REMOVE, L"Удалить раздел…");
  AppendMenuW(actions, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(actions, MF_STRING, ID_DOCTOR, L"Проверить диск (doctor)");
  AppendMenuW(actions, MF_STRING, ID_REFRESH, L"Пересчитать хеши");
  AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)actions, L"Действия");

  AppendMenuW(g_menu, MF_STRING, ID_SETTINGS, L"Настройки…");
  HMENU help = CreatePopupMenu();
  AppendMenuW(help, MF_STRING, ID_HELP, L"Справка");
  AppendMenuW(help, MF_STRING, ID_ABOUT, L"О программе");
  AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)help, L"?");
}

void PaintMenuBar(HDC dc, int width) {
  g_menu_rects.clear();
  if (g_menu == nullptr) return;
  RECT bar{0, 0, width, kMenuBar};
  FillRect(dc, &bar, g_bg_brush);
  RECT line{0, kMenuBar - 1, width, kMenuBar};
  FillRect(dc, &line, g_border_brush);

  HBRUSH hover = CreateSolidBrush(g_pal.hover);
  int x = 12;
  const int count = GetMenuItemCount(g_menu);
  for (int i = 0; i < count; ++i) {
    wchar_t text[64] = {0};
    GetMenuStringW(g_menu, i, text, 63, MF_BYPOSITION);
    SIZE size{0, 0};
    SelectObject(dc, g_font);
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &size);
    RECT item{x, 0, x + size.cx + 26, kMenuBar - 1};
    if (i == g_menu_hot) FillRect(dc, &item, hover);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, g_pal.text);
    DrawTextW(dc, text, -1, &item, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_menu_rects.push_back(item);
    x += size.cx + 26;
  }
  DeleteObject(hover);
}

int MenuIndexAt(int x, int y) {
  if (y < 0 || y >= kMenuBar) return -1;
  for (size_t i = 0; i < g_menu_rects.size(); ++i) {
    const RECT& rc = g_menu_rects[i];
    if (x >= rc.left && x < rc.right) return (int)i;
  }
  return -1;
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  switch (msg) {
    case WM_CREATE:
      g_hwnd = hwnd;
      DragAcceptFiles(hwnd, TRUE);
      CreateControls(hwnd);
      BuildMenu();
      ApplyTheme();
      return 0;
    case WM_SIZE: {
      const int width = LOWORD(lparam);
      const int height = HIWORD(lparam);
      LayoutChildren(hwnd, width, height);
      InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    case WM_MOUSEMOVE: {
      const int index = MenuIndexAt(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
      if (index != g_menu_hot) {
        g_menu_hot = index;
        RECT bar{0, 0, 4096, kMenuBar};
        InvalidateRect(hwnd, &bar, FALSE);
      }
      if (index >= 0) {
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = hwnd;
        TrackMouseEvent(&track);
      }
      break;
    }
    case WM_MOUSELEAVE:
      if (g_menu_hot != -1) {
        g_menu_hot = -1;
        RECT bar{0, 0, 4096, kMenuBar};
        InvalidateRect(hwnd, &bar, FALSE);
      }
      break;
    case WM_LBUTTONDOWN: {
      const int index = MenuIndexAt(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
      if (index >= 0) {
        HMENU popup = GetSubMenu(g_menu, index);
        if (popup != nullptr) {
          const RECT item = g_menu_rects[(size_t)index];
          POINT pt{item.left, item.bottom};
          ClientToScreen(hwnd, &pt);
          SetForegroundWindow(hwnd);
          TrackPopupMenu(popup, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_LEFTBUTTON, pt.x, pt.y, 0,
                         hwnd, nullptr);
        } else {
          SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(GetMenuItemID(g_menu, index), 0), 0);
        }
        g_menu_hot = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
      }
      break;
    }
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT:
      PaintWindow(hwnd);
      return 0;
    case WM_CTLCOLORSTATIC: {
      HDC dc = (HDC)wparam;
      HWND control = (HWND)lparam;
      if (control == g_log) {
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, g_pal.card);
        SetTextColor(dc, g_pal.text);
        return (LRESULT)g_card_brush;
      }
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, g_pal.muted);
      return (LRESULT)g_bg_brush;
    }
    case WM_DRAWITEM: {
      DRAWITEMSTRUCT* item = reinterpret_cast<DRAWITEMSTRUCT*>(lparam);
      if (item->CtlType == ODT_BUTTON) {
        DrawSidebarButton(item);
        return TRUE;
      }
      break;
    }
    case WM_GETMINMAXINFO: {
      MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lparam);
      info->ptMinTrackSize.x = 980;
      info->ptMinTrackSize.y = 760;
      return 0;
    }
    case WM_DROPFILES:
      OnDrop((HDROP)wparam);
      return 0;
    case WM_NOTIFY: {
      NMHDR* header = reinterpret_cast<NMHDR*>(lparam);
      if (header->hwndFrom == g_table && header->code == NM_CUSTOMDRAW) {
        LPNMLVCUSTOMDRAW draw = reinterpret_cast<LPNMLVCUSTOMDRAW>(lparam);
        if (draw->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
          draw->clrText = g_pal.text;
          draw->clrTextBk = g_pal.card;
          return CDRF_NEWFONT;
        }
        return CDRF_DODEFAULT;
      }
      if (header->idFrom == 3001 && header->code == NM_DBLCLK) {
        const int index = ListView_GetNextItem(g_table, -1, LVNI_SELECTED);
        if (index >= 0 && index < (int)g_rows.size()) OnExtract(g_rows[(size_t)index].name);
      }
      break;
    }
    case WM_COMMAND: {
      const int id = LOWORD(wparam);
      switch (id) {
        case ID_OPEN_IMAGE:
          OnOpenImage();
          return 0;
        case ID_OPEN_PROJECT:
          OnOpenProject();
          return 0;
        case ID_INFO:
          OnInfo();
          return 0;
        case ID_UNPACK:
          OnUnpack();
          return 0;
        case ID_MAKE:
          OnMake();
          return 0;
        case ID_VERIFY:
          OnVerify();
          return 0;
        case ID_EXTRACT:
          OnExtract();
          return 0;
        case ID_JOIN:
          OnJoin();
          return 0;
        case ID_SPLIT:
          OnSplit();
          return 0;
        case ID_REMOVE:
          OnRemove();
          return 0;
        case ID_DOCTOR:
          OnDoctor();
          return 0;
        case ID_REFRESH:
          OnRefresh();
          return 0;
        case ID_SETTINGS:
          OnSettings();
          return 0;
        case ID_HELP:
          OnHelp();
          return 0;
        case ID_ABOUT:
          OnAbout();
          return 0;
        case ID_CANCEL:
          if (g_running && g_process != nullptr) {
            if (MessageBoxW(hwnd, L"Остановить текущую операцию?", kAppName,
                            MB_YESNO | MB_ICONQUESTION) == IDYES) {
              TerminateProcess(g_process, 1);
            }
          }
          return 0;
        case ID_EXIT:
          PostMessageW(hwnd, WM_CLOSE, 0, 0);
          return 0;
        default:
          break;
      }
      return 0;
    }
    case WM_APP_LOG: {
      std::string* text = reinterpret_cast<std::string*>(lparam);
      if (text != nullptr) {
        if (g_capture) {
          g_capture_text += Utf8ToWide(*text);
          g_capture_text += L"\n";
        } else {
          AppendLog(Utf8ToWide(*text));
        }
        delete text;
      }
      return 0;
    }
    case WM_APP_PROGRESS:
      g_percent = (int)wparam;
      SetStatus(g_task_title + L" — " + std::to_wstring(g_percent) + L"%");
      InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    case WM_APP_DONE: {
      const DWORD code = (DWORD)wparam;
      g_running = false;
      g_process = nullptr;
      UpdateUi();
      const bool was_capture = g_capture;
      g_capture = false;
      if (was_capture) {
        if (code == 0) {
          ParseTsv(g_capture_text);
          SetStatus(L"Образ: " + ToRelative(g_image) + L" — разделов: " +
                    std::to_wstring((unsigned long long)g_rows.size()));
          g_percent = 100;
        } else {
          AppendLog(g_capture_text);
          SetStatus(L"Не удалось прочитать образ");
          g_percent = 0;
        }
        g_capture_text.clear();
      } else if (code == 0) {
        SetStatus(L"Готово");
        g_percent = 100;
        if (!g_pending_folder.empty()) {
          ShellExecuteW(hwnd, L"open", g_pending_folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
          g_pending_folder.clear();
        }
      } else {
        SetStatus(L"Ошибка (код " + std::to_wstring(code) + L")");
        g_percent = 0;
      }
      InvalidateRect(hwnd, nullptr, FALSE);
      SaveLogIfNeeded();
      return 0;
    }
    case WM_SETTINGCHANGE:
      if (g_settings.theme == L"system" && lparam != 0 &&
          wcscmp(reinterpret_cast<const wchar_t*>(lparam), L"ImmersiveColorSet") == 0) {
        ApplyTheme();
      }
      break;
    case WM_THEMECHANGED:
      if (g_settings.theme == L"system") ApplyTheme();
      break;
    case WM_CLOSE:
      if (g_running) {
        if (MessageBoxW(hwnd, L"Идёт операция. Остановить и выйти?", kAppName,
                        MB_YESNO | MB_ICONQUESTION) != IDYES) {
          return 0;
        }
        if (g_process != nullptr) TerminateProcess(g_process, 1);
      }
      DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
  g_hinst = instance;
  SetProcessDPIAware();
  INITCOMMONCONTROLSEX icc{};
  icc.dwSize = sizeof(icc);
  icc.dwICC = ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES;
  InitCommonControlsEx(&icc);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  g_cbt_hook = SetWindowsHookExW(WH_CBT, CbtProc, nullptr, GetCurrentThreadId());
  InitDarkModeApi();
  SetEnvironmentVariableW(L"SUPERX_PROGRESS", L"1");

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = MainProc;
  wc.hInstance = instance;
  wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
  wc.hIconSm = wc.hIcon;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = L"SuperXMain";
  RegisterClassExW(&wc);

  WNDCLASSEXW prompt{};
  prompt.cbSize = sizeof(prompt);
  prompt.lpfnWndProc = PromptProc;
  prompt.hInstance = instance;
  prompt.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  prompt.hbrBackground = nullptr;
  prompt.lpszClassName = L"SuperXPrompt";
  RegisterClassExW(&prompt);

  WNDCLASSEXW settings = prompt;
  settings.lpfnWndProc = SettingsProc;
  settings.lpszClassName = L"SuperXSettings";
  RegisterClassExW(&settings);

  WNDCLASSEXW about = prompt;
  about.lpfnWndProc = AboutProc;
  about.lpszClassName = L"SuperXAbout";
  RegisterClassExW(&about);

  HDC screen = GetDC(nullptr);
  const int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSY) : 96;
  if (screen) ReleaseDC(nullptr, screen);

  g_font = CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
  g_font_bold = CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
  g_font_small = CreateFontW(-MulDiv(9, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
  g_mono = CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
  g_icons = CreateFontW(-MulDiv(14, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                        DEFAULT_PITCH | FF_SWISS, L"Segoe MDL2 Assets");
  g_title = CreateFontW(-MulDiv(19, dpi, 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

  LoadSettings();
  ApplyTheme();

  HWND hwnd = CreateWindowExW(
      0, L"SuperXMain", (std::wstring(kAppName) + L" — сборка и разборка super.img").c_str(),
      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1180, 800, nullptr,
      nullptr, instance,
      nullptr);
  if (hwnd == nullptr) return 1;
  RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  ShowWindow(hwnd, show);
  UpdateWindow(hwnd);

  AppendLog(std::wstring(kAppName) + L" " + kAppVersion);
  if (g_settings.exe.empty()) {
    AppendLog(L"superx.exe не найден — откройте настройки и укажите путь.");
    SetStatus(L"Укажите путь к superx.exe в настройках");
  } else {
    AppendLog(L"superx: " + ToRelative(g_settings.exe));
    SetStatus(L"superx: " + ToRelative(g_settings.exe));
  }
  AppendLog(L"Перетащите образ, проект или части в окно или нажмите «Открыть образ».");

  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv != nullptr) {
    if (argc > 1 && FileExistsW(argv[1])) OpenImagePath(argv[1]);
    LocalFree(argv);
  }

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    if (!IsDialogMessageW(hwnd, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  return 0;
}
