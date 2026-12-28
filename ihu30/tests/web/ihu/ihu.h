/* ihu.h for the PC: what the receiver uses of Windows CE, made by host.c */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <string.h>
typedef unsigned char BYTE; typedef unsigned short WORD; typedef unsigned int DWORD, UINT; typedef int BOOL; typedef void *HANDLE;
#define WINAPI
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define GENERIC_WRITE 1
#define CREATE_ALWAYS 2
void *ihu_alloc(size_t n);
void ihu_free(void *p);
void *ihu_read_file(const wchar_t *path, DWORD *size);
BOOL ihu_file_exists(const wchar_t *path);
int wsprintfW(wchar_t *out, const wchar_t *f, ...);
DWORD GetTickCount(void);
void Sleep(DWORD ms);
HANDLE CreateEventW(void *a, BOOL manual, BOOL set, const wchar_t *name);
BOOL SetEvent(HANDLE e);
DWORD WaitForSingleObject(HANDLE e, DWORD ms);
HANDLE CreateFileW(const wchar_t *path, DWORD how, DWORD share, void *a, DWORD create, DWORD flags, HANDLE like);
BOOL WriteFile(HANDLE f, const void *p, DWORD n, DWORD *did, void *o);
BOOL CloseHandle(HANDLE h);
BOOL CeGenRandom(DWORD n, BYTE *p);
void InitializeCriticalSection(void *l);
void EnterCriticalSection(void *l);
void LeaveCriticalSection(void *l);
