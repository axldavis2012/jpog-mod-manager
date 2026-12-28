#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
 const wchar_t* payload[]={L"dinput8.dll",L"JPOGModMenu.dll",L"JPOGTools.dll",L"JPOGNativeHUD.dll",L"options.ini",L"JPOGController.ini"};
 for(auto name:payload){wchar_t source[MAX_PATH],destination[MAX_PATH];swprintf_s(source,L"E:\\JPOG-HUD-Test\\Pending\\%s",name);swprintf_s(destination,L"E:\\JPOG-HUD-Test\\%s",name);if(GetFileAttributesW(source)!=INVALID_FILE_ATTRIBUTES&&!CopyFileW(source,destination,FALSE))return int(GetLastError());}
 STARTUPINFOW startup{sizeof(startup)};PROCESS_INFORMATION process{};
 wchar_t command[]=L"\"E:\\JPOG-HUD-Test\\SimJP.exe\"";
 if(!CreateProcessW(nullptr,command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,L"E:\\JPOG-HUD-Test",&startup,&process))return int(GetLastError());
 WaitForSingleObject(process.hProcess,INFINITE);
 DWORD result=0;GetExitCodeProcess(process.hProcess,&result);
 FILE* log=nullptr;if(!fopen_s(&log,"E:\\JPOG-HUD-Test\\launcher-exit.txt","w")&&log){fprintf(log,"Game exit code: %08lx\n",result);fclose(log);}
 CloseHandle(process.hThread);CloseHandle(process.hProcess);return int(result);
}
