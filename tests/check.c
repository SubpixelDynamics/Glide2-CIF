#include <windows.h>
int main(void)
{
    DWORD data[32]={0};
    HMODULE lib=LoadLibraryA(".\\GLIDE2X.DLL");
    if (!lib) return 1;
#include "checks.inc"
    FreeLibrary(lib);
    return 0;
}
