/* run.exe PROGRAM [ARGUMENTS]: starts a program with card.dll loaded into it. With GLIDEISA_NOCONSOLE set its own console goes first, or a click meant for the
   game can land on it (Motocross Madness stops when it loses the focus). */
#include <windows.h>
#include <stdio.h>
int main(void) {
    STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; char dll[MAX_PATH], *c = GetCommandLineA(), *q; HANDLE t; void *m; DWORD n = 0; int quoted = 0;
    if (GetEnvironmentVariableA("GLIDEISA_NOCONSOLE", dll, sizeof dll)) FreeConsole();
    while (*c && (quoted || *c != ' ')) { if (*c == '"') quoted = !quoted; c++; }
    while (*c == ' ') c++;
    if (!*c) { puts("run PROGRAM [ARGUMENTS]"); return 1; }
    GetModuleFileNameA(0, dll, sizeof dll); q = strrchr(dll, '\\'); strcpy(q + 1, "card.dll");
    if (!CreateProcessA(0, c, 0, 0, TRUE, CREATE_SUSPENDED, 0, 0, &si, &pi)) { printf("cannot start %s: %lu\n", c, GetLastError()); return 1; }
    m = VirtualAllocEx(pi.hProcess, 0, 4096, MEM_COMMIT, PAGE_READWRITE);
    WriteProcessMemory(pi.hProcess, m, dll, strlen(dll) + 1, &n);
    t = CreateRemoteThread(pi.hProcess, 0, 0, (LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleA("kernel32"), "LoadLibraryA"), m, 0, &n);
    WaitForSingleObject(t, INFINITE); GetExitCodeThread(t, &n);
    if (!n) { puts("card.dll did not load"); TerminateProcess(pi.hProcess, 1); return 1; }
    ResumeThread(pi.hThread); WaitForSingleObject(pi.hProcess, INFINITE); GetExitCodeProcess(pi.hProcess, &n);
    return (int)n;
}
