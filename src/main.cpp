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

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>

namespace {

const wchar_t* kAppName = L"superX";
const wchar_t* kAppVersion = L"0.1";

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

struct Settings {
  std::wstring exe;
  std::wstring outdir;
  std::wstring layout = L"exact";
  bool sparse = false;
  bool check_images = false;
  bool save_log = false;
};

HINSTANCE g_hinst = nullptr;
HWND g_hwnd = nullptr;
HWND g_hint = nullptr;
HWND g_log = nullptr;
HWND g_progress = nullptr;
HWND g_status = nullptr;
HWND g_cancel = nullptr;
HFONT g_font = nullptr;
HFONT g_mono = nullptr;
std::vector<HWND> g_buttons;

Settings g_settings;
std::wstring g_image;
std::wstring g_project;
std::wstring g_pending_folder;
HANDLE g_process = nullptr;
bool g_running = false;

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
  DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, (DWORD)(sizeof(appdata) / sizeof(appdata[0])));
  std::wstring dir = (n > 0 && n < (DWORD)(sizeof(appdata) / sizeof(appdata[0])))
                         ? std::wstring(appdata, n)
                         : ExeDir();
  dir += L"\\superX";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir + L"\\settings.ini";
}

void LoadSettings() {
  const std::wstring path = SettingsPath();
  wchar_t buf[32768];
  auto read = [&](const wchar_t* key, const wchar_t* def) {
    buf[0] = 0;
    GetPrivateProfileStringW(L"superX", key, def, buf,
                             (DWORD)(sizeof(buf) / sizeof(buf[0])), path.c_str());
    return std::wstring(buf);
  };
  g_settings.exe = read(L"exe", L"");
  g_settings.outdir = read(L"outdir", L"");
  g_settings.layout = read(L"layout", L"exact");
  g_settings.sparse = GetPrivateProfileIntW(L"superX", L"sparse", 0, path.c_str()) != 0;
  g_settings.check_images =
      GetPrivateProfileIntW(L"superX", L"check_images", 0, path.c_str()) != 0;
  g_settings.save_log = GetPrivateProfileIntW(L"superX", L"save_log", 0, path.c_str()) != 0;
  if (g_settings.layout != L"exact" && g_settings.layout != L"auto") g_settings.layout = L"exact";
  if (g_settings.exe.empty() || !FileExistsW(g_settings.exe)) g_settings.exe = DetectSuperx();
}

void SaveSettings() {
  const std::wstring path = SettingsPath();
  WritePrivateProfileStringW(L"superX", L"exe", g_settings.exe.c_str(), path.c_str());
  WritePrivateProfileStringW(L"superX", L"outdir", g_settings.outdir.c_str(), path.c_str());
  WritePrivateProfileStringW(L"superX", L"layout", g_settings.layout.c_str(), path.c_str());
  WritePrivateProfileStringW(L"superX", L"sparse", g_settings.sparse ? L"1" : L"0", path.c_str());
  WritePrivateProfileStringW(L"superX", L"check_images", g_settings.check_images ? L"1" : L"0",
                             path.c_str());
  WritePrivateProfileStringW(L"superX", L"save_log", g_settings.save_log ? L"1" : L"0",
                             path.c_str());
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

void UpdateUi() {
  for (HWND button : g_buttons) EnableWindow(button, !g_running);
  if (g_cancel != nullptr) EnableWindow(g_cancel, g_running);
}

void PostLogLine(const char* data, size_t len, bool err) {
  std::string* text = new std::string(data, len);
  PostMessageW(g_hwnd, WM_APP_LOG, err ? 1 : 0, (LPARAM)text);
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
      PostLogLine(line.data(), line.size(), false);
    }
  }
  if (!carry.empty()) PostLogLine(carry.data(), carry.size(), false);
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

bool StartCommand(const std::vector<std::wstring>& args, const std::wstring& title) {
  if (g_running) return false;
  if (g_settings.exe.empty() || !FileExistsW(g_settings.exe)) {
    MessageBoxW(g_hwnd,
                L"Не найден superx.exe.\nУкажите путь к нему в настройках (кнопка «Настройки»).",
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
  AppendLog(L"> superx " + echo);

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
    AppendLog(L"не удалось запустить superx.exe");
    MessageBoxW(g_hwnd, L"Не удалось запустить superx.exe.\nПроверьте путь в настройках.",
                kAppName, MB_ICONERROR);
    return false;
  }

  g_running = true;
  g_process = pi.hProcess;
  CloseHandle(pi.hThread);
  UpdateUi();
  SetStatus(title);
  SendMessageW(g_progress, PBM_SETPOS, 0, 0);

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

bool OpenFileDialog(HWND owner, const wchar_t* filter, const wchar_t* def_ext,
                    std::wstring& path) {
  wchar_t buf[32768] = {0};
  if (!path.empty()) wcsncpy(buf, path.c_str(), 32767);
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = owner;
  ofn.lpstrFilter = filter;
  ofn.lpstrFile = buf;
  ofn.nMaxFile = 32768;
  ofn.lpstrDefExt = def_ext;
  ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (!GetOpenFileNameW(&ofn)) return false;
  path = buf;
  return true;
}

bool SaveFileDialog(HWND owner, const wchar_t* filter, const wchar_t* def_ext,
                    const std::wstring& initial, std::wstring& path) {
  wchar_t buf[32768] = {0};
  const std::wstring& seed = initial.empty() ? path : initial;
  if (!seed.empty()) wcsncpy(buf, seed.c_str(), 32767);
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = owner;
  ofn.lpstrFilter = filter;
  ofn.lpstrFile = buf;
  ofn.nMaxFile = 32768;
  ofn.lpstrDefExt = def_ext;
  ofn.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_OVERWRITEPROMPT;
  if (!GetSaveFileNameW(&ofn)) return false;
  path = buf;
  return true;
}

bool PickFolder(HWND owner, std::wstring& path) {
  BROWSEINFOW bi{};
  bi.hwndOwner = owner;
  bi.lpszTitle = L"Выберите каталог";
  bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
  LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
  if (idl == nullptr) return false;
  wchar_t buf[MAX_PATH * 4] = {0};
  bool ok = SHGetPathFromIDListW(idl, buf) != FALSE;
  CoTaskMemFree(idl);
  if (!ok) return false;
  path = buf;
  return true;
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
                                    418, 24, hwnd, (HMENU)1, g_hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                      250, 92, 86, 28, hwnd, (HMENU)IDOK, g_hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"Отмена", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 344, 92, 86, 28,
                      hwnd, (HMENU)IDCANCEL, g_hinst, nullptr);
      SendMessageW(label, WM_SETFONT, (WPARAM)g_font, TRUE);
      SendMessageW(state->edit, WM_SETFONT, (WPARAM)g_font, TRUE);
      SendMessageW(GetDlgItem(hwnd, IDOK), WM_SETFONT, (WPARAM)g_font, TRUE);
      SendMessageW(GetDlgItem(hwnd, IDCANCEL), WM_SETFONT, (WPARAM)g_font, TRUE);
      SetFocus(state->edit);
      SendMessageW(state->edit, EM_SETSEL, 0, -1);
      return 0;
    }
    case WM_COMMAND: {
      const int id = LOWORD(wparam);
      if (id == IDOK && state != nullptr) {
        wchar_t buf[32768] = {0};
        GetWindowTextW(state->edit, buf, 32767);
        state->value = buf;
        state->ok = true;
        DestroyWindow(hwnd);
        return 0;
      }
      if (id == IDCANCEL) {
        DestroyWindow(hwnd);
        return 0;
      }
      break;
    }
    case WM_CLOSE:
      DestroyWindow(hwnd);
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
                              WS_POPUP | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT,
                              462, 166, owner, nullptr, g_hinst, &state);
  if (hwnd == nullptr) return false;
  CenterWindow(hwnd, owner);
  EnableWindow(owner, FALSE);
  ShowWindow(hwnd, SW_SHOW);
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
  HWND layout = nullptr;
  HWND sparse = nullptr;
  HWND check = nullptr;
  HWND save = nullptr;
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
      state->exe = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", state->settings->exe.c_str(),
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 14, 34,
                                   410, 24, hwnd, (HMENU)2001, g_hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"…", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 432, 34, 44, 24,
                      hwnd, (HMENU)2002, g_hinst, nullptr);
      label(L"Каталог для результатов:", 14, 72, 300);
      state->outdir = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", state->settings->outdir.c_str(),
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 14, 92,
                                      410, 24, hwnd, (HMENU)2003, g_hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"…", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 432, 92, 44, 24,
                      hwnd, (HMENU)2004, g_hinst, nullptr);
      label(L"Раскладка при сборке:", 14, 132, 200);
      state->layout = CreateWindowExW(WS_EX_CLIENTEDGE, L"COMBOBOX",
                                      L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                                      170, 130, 130, 200, hwnd, (HMENU)2005, g_hinst, nullptr);
      SendMessageW(state->layout, CB_ADDSTRING, 0, (LPARAM)L"exact");
      SendMessageW(state->layout, CB_ADDSTRING, 0, (LPARAM)L"auto");
      SendMessageW(state->layout, CB_SETCURSEL,
                   state->settings->layout == L"auto" ? 1 : 0, 0);
      state->sparse = CreateWindowExW(0, L"BUTTON", L"Собирать sparse",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 14,
                                      166, 150, 22, hwnd, (HMENU)2006, g_hinst, nullptr);
      state->check = CreateWindowExW(0, L"BUTTON", L"Сверять образы",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 180,
                                     166, 150, 22, hwnd, (HMENU)2007, g_hinst, nullptr);
      state->save = CreateWindowExW(0, L"BUTTON", L"Сохранять лог",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 340, 166,
                                    150, 22, hwnd, (HMENU)2008, g_hinst, nullptr);
      CheckDlgButton(hwnd, 2006, state->settings->sparse ? BST_CHECKED : BST_UNCHECKED);
      CheckDlgButton(hwnd, 2007, state->settings->check_images ? BST_CHECKED : BST_UNCHECKED);
      CheckDlgButton(hwnd, 2008, state->settings->save_log ? BST_CHECKED : BST_UNCHECKED);
      CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                      286, 214, 92, 30, hwnd, (HMENU)IDOK, g_hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"Отмена", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 386, 214, 92,
                      30, hwnd, (HMENU)IDCANCEL, g_hinst, nullptr);
      for (HWND child : {state->exe, state->outdir, state->layout, state->sparse, state->check,
                         state->save, GetDlgItem(hwnd, IDOK), GetDlgItem(hwnd, IDCANCEL)}) {
        SendMessageW(child, WM_SETFONT, (WPARAM)g_font, TRUE);
      }
      return 0;
    }
    case WM_COMMAND: {
      const int id = LOWORD(wparam);
      if (id == 2002) {
        std::wstring path;
        if (OpenFileDialog(hwnd, L"superx.exe\0superx.exe\0Все файлы\0*.*\0\0", nullptr, path)) {
          SetWindowTextW(state->exe, path.c_str());
        }
        return 0;
      }
      if (id == 2004) {
        std::wstring path;
        if (PickFolder(hwnd, path)) SetWindowTextW(state->outdir, path.c_str());
        return 0;
      }
      if (id == IDOK) {
        wchar_t buf[32768] = {0};
        GetWindowTextW(state->exe, buf, 32767);
        state->settings->exe = buf;
        GetWindowTextW(state->outdir, buf, 32767);
        state->settings->outdir = buf;
        state->settings->layout =
            SendMessageW(state->layout, CB_GETCURSEL, 0, 0) == 1 ? L"auto" : L"exact";
        state->settings->sparse = IsDlgButtonChecked(hwnd, 2006) == BST_CHECKED;
        state->settings->check_images = IsDlgButtonChecked(hwnd, 2007) == BST_CHECKED;
        state->settings->save_log = IsDlgButtonChecked(hwnd, 2008) == BST_CHECKED;
        state->ok = true;
        DestroyWindow(hwnd);
        return 0;
      }
      if (id == IDCANCEL) {
        DestroyWindow(hwnd);
        return 0;
      }
      break;
    }
    case WM_CLOSE:
      DestroyWindow(hwnd);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

bool ShowSettingsDialog(HWND owner) {
  SettingsState state;
  state.settings = &g_settings;
  HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"SuperXSettings", L"Настройки superX",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT,
                              500, 292, owner, nullptr, g_hinst, &state);
  if (hwnd == nullptr) return false;
  CenterWindow(hwnd, owner);
  EnableWindow(owner, FALSE);
  ShowWindow(hwnd, SW_SHOW);
  MSG msg;
  while (IsWindow(hwnd) && GetMessageW(&msg, nullptr, 0, 0)) {
    if (!IsDialogMessageW(hwnd, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  EnableWindow(owner, TRUE);
  SetForegroundWindow(owner);
  if (state.ok) SaveSettings();
  return state.ok;
}

bool EnsureImage() {
  if (!g_image.empty() && FileExistsW(g_image)) return true;
  std::wstring path;
  if (!OpenFileDialog(g_hwnd, L"Образы super (*.img)\0*.img\0Все файлы\0*.*\0\0", L"img", path)) {
    return false;
  }
  g_image = path;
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

void RunDump() {
  if (!g_settings.exe.empty()) StartCommand(MakeArgs({L"dump", g_image}), L"Чтение образа…");
}

void OnOpenImage() {
  std::wstring path = g_image;
  if (!OpenFileDialog(g_hwnd, L"Образы super (*.img)\0*.img\0Все файлы\0*.*\0\0", L"img", path)) {
    return;
  }
  g_image = path;
  SetStatus(L"Образ: " + g_image);
  RunDump();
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
  SetStatus(L"Распаковка…");
  StartCommand(MakeArgs({L"unpack", g_image, L"-o", dir, L"--force"}), L"Распаковка образа…");
}

void OnMake() {
  if (!EnsureProject()) return;
  std::wstring out = g_settings.outdir.empty() ? std::wstring() : g_settings.outdir + L"\\super.img";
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

void OnExtract() {
  if (!EnsureImage()) return;
  std::wstring name;
  if (!PromptValue(g_hwnd, L"Извлечь раздел", L"Имя раздела (например, system_a):", name)) return;
  if (name.empty()) return;
  std::wstring out;
  if (!SaveFileDialog(g_hwnd, L"Образ раздела (*.img)\0*.img\0Все файлы\0*.*\0\0", L"img",
                      g_settings.outdir.empty() ? name + L".img" : g_settings.outdir + L"\\" + name + L".img",
                      out)) {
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
    SetStatus(g_settings.exe.empty() ? L"superx.exe не найден" : L"superx: " + g_settings.exe);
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

void OnAbout() {
  std::wstring text = std::wstring(kAppName) + L" " + kAppVersion +
                      L"\n\nГрафическая оболочка для superx.\n"
                      L"Перетащите образ, проект или части в окно.";
  MessageBoxW(g_hwnd, text.c_str(), kAppName, MB_ICONINFORMATION);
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
  g_image = first;
  SetStatus(L"Образ: " + g_image);
  RunDump();
}

void CreateControls(HWND hwnd) {
  g_hint = CreateWindowExW(0, L"STATIC",
                           L"Перетащите сюда super.img, проект или части образа. "
                           L"Начните с «Открыть образ…».",
                           WS_CHILD | WS_VISIBLE, 12, 12, 800, 22, hwnd, nullptr, g_hinst,
                           nullptr);
  SendMessageW(g_hint, WM_SETFONT, (WPARAM)g_font, TRUE);

  struct ButtonDef {
    int id;
    const wchar_t* text;
  };
  const ButtonDef defs[] = {
      {ID_OPEN_IMAGE, L"Открыть образ…"}, {ID_INFO, L"Информация"},
      {ID_UNPACK, L"Распаковать…"},       {ID_MAKE, L"Собрать…"},
      {ID_VERIFY, L"Проверить…"},         {ID_EXTRACT, L"Извлечь раздел…"},
      {ID_JOIN, L"Склеить части…"},       {ID_SPLIT, L"Разрезать…"},
      {ID_REMOVE, L"Удалить раздел…"},    {ID_DOCTOR, L"Проверить диск (doctor)"},
      {ID_REFRESH, L"Пересчитать хеши"},  {ID_SETTINGS, L"Настройки…"},
      {ID_HELP, L"Справка"},              {ID_ABOUT, L"О программе"}};
  int y = 44;
  for (const auto& def : defs) {
    HWND button = CreateWindowExW(0, L"BUTTON", def.text,
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 12, y, 210,
                                  30, hwnd, (HMENU)(INT_PTR)def.id, g_hinst, nullptr);
    SendMessageW(button, WM_SETFONT, (WPARAM)g_font, TRUE);
    g_buttons.push_back(button);
    y += 36;
  }

  g_cancel = CreateWindowExW(0, L"BUTTON", L"Остановить",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 12, y + 6, 210,
                             30, hwnd, (HMENU)ID_CANCEL, g_hinst, nullptr);
  SendMessageW(g_cancel, WM_SETFONT, (WPARAM)g_font, TRUE);
  EnableWindow(g_cancel, FALSE);

  g_log = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                          WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                              ES_AUTOVSCROLL | ES_NOHIDESEL,
                          236, 44, 740, 560, hwnd, (HMENU)3001, g_hinst, nullptr);
  SendMessageW(g_log, WM_SETFONT, (WPARAM)g_mono, TRUE);

  g_progress = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | WS_VISIBLE, 236, 620, 640,
                               18, hwnd, nullptr, g_hinst, nullptr);
  SendMessageW(g_progress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

  g_status = CreateWindowExW(0, L"STATIC", L"Готов", WS_CHILD | WS_VISIBLE, 236, 644, 740, 20,
                             hwnd, nullptr, g_hinst, nullptr);
  SendMessageW(g_status, WM_SETFONT, (WPARAM)g_font, TRUE);
}

void BuildMenu(HWND hwnd) {
  HMENU menu = CreateMenu();
  HMENU file = CreatePopupMenu();
  AppendMenuW(file, MF_STRING, ID_OPEN_IMAGE, L"Открыть образ…\tCtrl+O");
  AppendMenuW(file, MF_STRING, ID_OPEN_PROJECT, L"Открыть проект…");
  AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(file, MF_STRING, ID_EXIT, L"Выход");
  AppendMenuW(menu, MF_POPUP, (UINT_PTR)file, L"Файл");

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
  AppendMenuW(menu, MF_POPUP, (UINT_PTR)actions, L"Действия");

  AppendMenuW(menu, MF_STRING, ID_SETTINGS, L"Настройки…");
  HMENU help = CreatePopupMenu();
  AppendMenuW(help, MF_STRING, ID_HELP, L"Справка");
  AppendMenuW(help, MF_STRING, ID_ABOUT, L"О программе");
  AppendMenuW(menu, MF_POPUP, (UINT_PTR)help, L"?");
  SetMenu(hwnd, menu);
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  switch (msg) {
    case WM_CREATE:
      g_hwnd = hwnd;
      DragAcceptFiles(hwnd, TRUE);
      CreateControls(hwnd);
      BuildMenu(hwnd);
      return 0;
    case WM_SIZE: {
      const int width = LOWORD(lparam);
      const int height = HIWORD(lparam);
      if (g_hint) MoveWindow(g_hint, 12, 12, width - 24, 22, TRUE);
      if (g_log) MoveWindow(g_log, 236, 44, width - 248, height - 114, TRUE);
      if (g_progress) MoveWindow(g_progress, 236, height - 60, width - 248, 18, TRUE);
      if (g_status) MoveWindow(g_status, 236, height - 34, width - 248, 20, TRUE);
      return 0;
    }
    case WM_GETMINMAXINFO: {
      MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lparam);
      info->ptMinTrackSize.x = 900;
      info->ptMinTrackSize.y = 640;
      return 0;
    }
    case WM_DROPFILES:
      OnDrop((HDROP)wparam);
      return 0;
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
        AppendLog(Utf8ToWide(*text));
        delete text;
      }
      return 0;
    }
    case WM_APP_PROGRESS:
      if (g_progress) SendMessageW(g_progress, PBM_SETPOS, wparam, 0);
      return 0;
    case WM_APP_DONE: {
      const DWORD code = (DWORD)wparam;
      g_running = false;
      g_process = nullptr;
      UpdateUi();
      if (code == 0) {
        SetStatus(L"Готово");
        if (!g_pending_folder.empty()) {
          ShellExecuteW(hwnd, L"open", g_pending_folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
          g_pending_folder.clear();
        }
      } else {
        SetStatus(L"Операция завершилась с ошибкой (код " + std::to_wstring(code) + L")");
      }
      SendMessageW(g_progress, PBM_SETPOS, code == 0 ? 100 : 0, 0);
      SaveLogIfNeeded();
      return 0;
    }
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
  icc.dwICC = ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES;
  InitCommonControlsEx(&icc);
  SetEnvironmentVariableW(L"SUPERX_PROGRESS", L"1");

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = MainProc;
  wc.hInstance = instance;
  wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
  wc.hIconSm = wc.hIcon;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  wc.lpszClassName = L"SuperXMain";
  RegisterClassExW(&wc);

  WNDCLASSEXW prompt{};
  prompt.cbSize = sizeof(prompt);
  prompt.lpfnWndProc = PromptProc;
  prompt.hInstance = instance;
  prompt.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  prompt.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  prompt.lpszClassName = L"SuperXPrompt";
  RegisterClassExW(&prompt);

  WNDCLASSEXW settings = prompt;
  settings.lpfnWndProc = SettingsProc;
  settings.lpszClassName = L"SuperXSettings";
  RegisterClassExW(&settings);

  g_font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
  g_mono = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       FIXED_PITCH | FF_MODERN, L"Consolas");

  LoadSettings();

  HWND hwnd = CreateWindowExW(0, L"SuperXMain",
                              (std::wstring(kAppName) + L" — сборка и разборка super.img").c_str(),
                              WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1024, 700, nullptr,
                              nullptr, instance, nullptr);
  if (hwnd == nullptr) return 1;
  ShowWindow(hwnd, show);
  UpdateWindow(hwnd);

  AppendLog(std::wstring(kAppName) + L" " + kAppVersion);
  if (g_settings.exe.empty()) {
    AppendLog(L"superx.exe не найден — откройте настройки и укажите путь.");
    SetStatus(L"Укажите путь к superx.exe в настройках");
  } else {
    AppendLog(L"superx: " + g_settings.exe);
    SetStatus(L"superx: " + g_settings.exe);
  }
  AppendLog(L"Перетащите образ, проект или части в окно или нажмите «Открыть образ…».");

  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv != nullptr) {
    if (argc > 1 && FileExistsW(argv[1])) {
      g_image = argv[1];
      SetStatus(L"Образ: " + g_image);
      RunDump();
    }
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
