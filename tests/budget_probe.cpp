// Workloads used only by BudgetTest.ps1 to verify the supervisor boundary.
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

int wmain(int argc,wchar_t** argv) {
    if(argc<2) return 2;
    const std::wstring mode=argv[1];
    if(mode==L"ok") {
        for(int i=2;i<argc;++i) {
            for(const wchar_t value:std::wstring(argv[i])) std::cout<<static_cast<unsigned int>(value)<<',';
            std::cout<<'\n';
        }
        return 0;
    }
    if(mode==L"failure") return 7;
    if(mode==L"wait") {Sleep(10000); return 0;}
    if(mode==L"hold-memory" && argc==3) {
        void* block=VirtualAlloc(nullptr,35*1024*1024,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        if(!block) return 12;
        {std::ofstream marker{std::filesystem::path(argv[2])}; marker<<"ready";}
        Sleep(10000); return 0;
    }
    if(mode==L"memory") {
        std::vector<void*> allocations;
        for(;;) {
            void* block=VirtualAlloc(nullptr,1024*1024,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
            if(!block) {std::cout<<"allocation_denied\n"<<std::flush; Sleep(10000); return 8;}
            allocations.push_back(block);
            // Confirm committed workload bytes independently of job counters.
            std::cout<<allocations.size()*1024*1024<<'\n'<<std::flush;
        }
    }
    if((mode==L"tree" || mode==L"tree-memory") && argc==3) {
        std::vector<wchar_t> module(32768);
        if(!GetModuleFileNameW(nullptr,module.data(),static_cast<DWORD>(module.size()))) return 9;
        const std::wstring executable=module.data();
        std::wstring command=L"\""+executable+(mode==L"tree"?L"\" wait":L"\" hold-memory \""+std::wstring(argv[2])+L"\"");
        STARTUPINFOW startup{}; startup.cb=sizeof(startup);
        PROCESS_INFORMATION child{};
        if(!CreateProcessW(executable.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&child)) return 10;
        if(mode==L"tree-memory") {
            for(unsigned attempt=0;attempt<2000 && !std::filesystem::exists(argv[2]);++attempt) Sleep(1);
            if(!std::filesystem::exists(argv[2])) return 13;
            void* block=VirtualAlloc(nullptr,35*1024*1024,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
            std::cout<<(block?"aggregate_cap_failed":"aggregate_allocation_denied")<<'\n'<<std::flush;
            Sleep(10000); return 0;
        }
        std::ofstream pidFile{std::filesystem::path(argv[2])}; pidFile<<child.dwProcessId; pidFile.flush();
        CloseHandle(child.hThread); CloseHandle(child.hProcess);
        return pidFile?0:11;
    }
    return 3;
}
