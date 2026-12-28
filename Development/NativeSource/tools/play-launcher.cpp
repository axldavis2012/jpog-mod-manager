#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cwchar>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
 wchar_t folder[MAX_PATH];if(!GetModuleFileNameW(nullptr,folder,MAX_PATH))return int(GetLastError());
 auto slash=wcsrchr(folder,L'\\');if(!slash)return 2;*slash=0;
 unsigned hash=2166136261u;for(auto letter:folder){if(!letter)break;hash=(hash^unsigned(letter))*16777619u;}
 wchar_t name[80];swprintf_s(name,L"Local\\JPOGPlay-%08X",hash);
 HANDLE mutex=CreateMutexW(nullptr,TRUE,name);if(!mutex)return int(GetLastError());
 if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mutex);return 0;}
 wchar_t executable[MAX_PATH],command[MAX_PATH+4];swprintf_s(executable,L"%s\\SimJP.exe",folder);swprintf_s(command,L"\"%s\"",executable);
 STARTUPINFOW startup{sizeof(startup)};PROCESS_INFORMATION process{};
 if(!CreateProcessW(executable,command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,folder,&startup,&process)){DWORD error=GetLastError();CloseHandle(mutex);return int(error);}
 WaitForSingleObject(process.hProcess,INFINITE);DWORD code=0;GetExitCodeProcess(process.hProcess,&code);
 CloseHandle(process.hThread);CloseHandle(process.hProcess);ReleaseMutex(mutex);CloseHandle(mutex);return int(code);
}
