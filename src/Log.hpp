#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>

namespace Log {
    inline void Debug(const wchar_t* msg) {
        if (msg) OutputDebugStringW(msg);
    }

    inline void Debugf(const wchar_t* fmt, ...) {
        wchar_t buf[512] = { 0 };
        va_list args;
        va_start(args, fmt);
        _vsnwprintf_s(buf, _TRUNCATE, fmt, args);
        va_end(args);
        OutputDebugStringW(buf);
    }

    inline void Win32Error(const wchar_t* what) {
        DWORD err = GetLastError();
        wchar_t buf[512] = { 0 };
        _snwprintf_s(buf, _TRUNCATE, L"Perdanga11: %s failed (GetLastError=%lu)\n", what ? what : L"(unknown)", err);
        OutputDebugStringW(buf);
    }

    inline void HresultError(const wchar_t* what, HRESULT hr) {
        wchar_t buf[512] = { 0 };
        _snwprintf_s(buf, _TRUNCATE, L"Perdanga11: %s failed (HRESULT=0x%08lX)\n", what ? what : L"(unknown)", (unsigned long)hr);
        OutputDebugStringW(buf);
    }
}
