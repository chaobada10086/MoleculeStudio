#pragma once
#include <dbghelp.h>

// Run only in a separate, empty process for the release-symbol smoke test.
__attribute__((noinline)) static int writeSymbolTestDump(const wchar_t* path){
    CONTEXT context={};
    RtlCaptureContext(&context);
    EXCEPTION_RECORD exception={};
    exception.ExceptionCode=0xE0000001;
    exception.ExceptionAddress=reinterpret_cast<void*>(context.Rip);
    EXCEPTION_POINTERS pointers={&exception,&context};
    MINIDUMP_EXCEPTION_INFORMATION info={GetCurrentThreadId(),&pointers,FALSE};
    HMODULE lib=LoadLibraryExW(L"dbghelp.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!lib)return 2;
    auto write=reinterpret_cast<decltype(&MiniDumpWriteDump)>(GetProcAddress(lib,"MiniDumpWriteDump"));
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    BOOL ok=file!=INVALID_HANDLE_VALUE&&write&&write(GetCurrentProcess(),GetCurrentProcessId(),file,MiniDumpNormal,&info,nullptr,nullptr);
    if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
    FreeLibrary(lib);
    return ok?0:3;
}
