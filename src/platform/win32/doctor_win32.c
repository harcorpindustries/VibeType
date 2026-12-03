#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <wchar.h>

#include "vibetype/platform.h"

static int is_elevated(void) {
  HANDLE tok;
  TOKEN_ELEVATION el;
  DWORD n = 0;
  int r = 0;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return 0;
  if (GetTokenInformation(tok, TokenElevation, &el, sizeof(el), &n)) r = el.TokenIsElevated != 0;
  CloseHandle(tok);
  return r;
}

void vt_platform_doctor(vt_doctor_report report, void *ud) {
  HANDLE snap;
  PROCESSENTRY32W pe;
  report(ud, VT_DOCTOR_OK, "keyboard hook needs no extra permission");
  if (!is_elevated())
    report(ud, VT_DOCTOR_WARN,
           "not elevated: chords cannot type into apps running as administrator");
  snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return;
  pe.dwSize = sizeof(pe);
  if (Process32FirstW(snap, &pe)) {
    do {
      if (_wcsnicmp(pe.szExeFile, L"AutoHotkey", 10) == 0 ||
          _wcsnicmp(pe.szExeFile, L"kanata", 6) == 0) {
        char msg[300];
        snprintf(msg, sizeof(msg), "%ls is running and may also hook the keyboard",
                 pe.szExeFile);
        report(ud, VT_DOCTOR_WARN, msg);
      }
    } while (Process32NextW(snap, &pe));
  }
  CloseHandle(snap);
}

int vt_platform_input_health(char *msg, size_t cap) {
  if (cap) msg[0] = '\0';
  return VT_INPUT_OK;
}
