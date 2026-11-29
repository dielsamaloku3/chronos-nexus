// Windows supervisor. The workload, including its descendants, enters a Job
// Object before its first instruction. No optimization libraries are involved.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct Handle {
    HANDLE value{};
    explicit Handle(HANDLE h=nullptr):value(h) {}
    ~Handle() { if(value && value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
};
void require(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(std::string(message)+" (Windows error "+std::to_string(GetLastError())+")");
}
std::uint64_t integer(const std::wstring& text) {
    if(text.empty() || text.find_first_not_of(L"0123456789")!=std::wstring::npos)
        throw std::invalid_argument("Budget must be an unsigned decimal integer");
    std::size_t used=0; const auto value=std::stoull(text,&used);
    if(used!=text.size()) throw std::invalid_argument("Invalid integer budget");
    return value;
}
std::wstring quoted(const std::wstring& value) {
    std::wstring result=L"\""; std::size_t slashes=0;
    for(const auto ch:value) {
        if(ch==L'\\') { ++slashes; continue; }
        if(ch==L'\"') result.append(slashes*2+1,L'\\');
        else result.append(slashes,L'\\');
        result+=ch; slashes=0;
    }
    result.append(slashes*2,L'\\'); result+=L'\"'; return result;
}
std::string utf8(const std::wstring& value) {
    const int size=WideCharToMultiByte(CP_UTF8,0,value.c_str(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    std::string result(static_cast<std::size_t>(size),'\0');
    WideCharToMultiByte(CP_UTF8,0,value.c_str(),static_cast<int>(value.size()),result.data(),size,nullptr,nullptr);
    return result;
}
std::string json(const std::wstring& value) {
    std::string result="\"";
    for(const unsigned char ch:utf8(value)) {
        if(ch=='"' || ch=='\\') { result+='\\'; result+=static_cast<char>(ch); }
        else if(ch<32) { constexpr char hex[]="0123456789abcdef"; result+="\\u00"; result+=hex[ch>>4]; result+=hex[ch&15]; }
        else result+=static_cast<char>(ch);
    }
    return result+'"';
}
Handle outputFile(const std::filesystem::path& path) {
    SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};
    const auto handle=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&security,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    require(handle!=INVALID_HANDLE_VALUE,"Cannot create workload output");
    return Handle(handle);
}
struct Options {
    std::uint64_t milliseconds{},memoryMiB{};
    std::filesystem::path status,fallback,stdoutPath,stderrPath;
    std::vector<std::wstring> command;
};
void pendingStatus(const Options& options,const char* state,const std::string& error={}) {
    std::ofstream status(options.status);
    status << "{\n  \"status\": \"" << state << "\",\n  \"fallback_used\": false,\n"
           << "  \"simulation_completed\": false,\n  \"wall_limit_ms\": " << options.milliseconds
           << ",\n  \"commit_limit_bytes\": " << options.memoryMiB*1024*1024
           << ",\n  \"fallback\": " << json(options.fallback.wstring());
    if(!error.empty()) {
        // Error messages contain only ASCII Win32 diagnostics produced here.
        status << ",\n  \"error\": " << json(std::wstring(error.begin(),error.end()));
    }
    status << "\n}\n"; status.flush();
    if(!status) throw std::runtime_error("Cannot write supervisor status");
}
Options parse(int argc,wchar_t** argv) {
    Options options;
    for(int i=1;i<argc;++i) {
        const std::wstring option=argv[i];
        if(option==L"--") { while(++i<argc) options.command.emplace_back(argv[i]); break; }
        if(++i==argc) throw std::invalid_argument("Missing supervisor argument value");
        if(option==L"--milliseconds") options.milliseconds=integer(argv[i]);
        else if(option==L"--memory-mb") options.memoryMiB=integer(argv[i]);
        else if(option==L"--status") options.status=argv[i];
        else if(option==L"--fallback") options.fallback=argv[i];
        else if(option==L"--stdout") options.stdoutPath=argv[i];
        else if(option==L"--stderr") options.stderrPath=argv[i];
        else throw std::invalid_argument("Unknown supervisor option");
    }
    if(options.milliseconds==0 || options.milliseconds>86400000 || options.memoryMiB==0 ||
       options.memoryMiB>std::numeric_limits<SIZE_T>::max()/(1024*1024) ||
       options.status.empty() || options.fallback.empty() || options.stdoutPath.empty() || options.stderrPath.empty() || options.command.empty())
        throw std::invalid_argument("Required: --milliseconds 1..86400000 --memory-mb N --status FILE --fallback FILE --stdout FILE --stderr FILE -- EXECUTABLE [ARGS]");
    const std::vector<std::filesystem::path> files{options.status,options.fallback,options.stdoutPath,options.stderrPath};
    for(std::size_t i=0;i<files.size();++i) {
        if(!files[i].parent_path().empty()) std::filesystem::create_directories(files[i].parent_path());
        for(std::size_t j=0;j<i;++j) if(std::filesystem::absolute(files[i]).lexically_normal()==std::filesystem::absolute(files[j]).lexically_normal())
            throw std::invalid_argument("Supervisor output files must be distinct");
    }
    return options;
}
int run(const Options& options) {
    // Overwrite a prior successful status before any fallible workload setup.
    pendingStatus(options,"starting");
    // This is a feasible no-action planning fallback, NOT a completed simulation
    // and NOT a claim to satisfy resource demands. It exists before launch.
    {
        std::ofstream fallback(options.fallback);
        fallback << "{\n  \"kind\": \"empty_planning_fallback\",\n  \"assignments\": [],\n  \"construction\": [],\n"
                 << "  \"all_missions_unassigned\": true,\n  \"simulation_completed\": false,\n"
                 << "  \"demand_satisfaction_guaranteed\": false\n}\n";
        fallback.flush(); if(!fallback) throw std::runtime_error("Cannot write fallback plan");
    }
    Handle job(CreateJobObjectW(nullptr,nullptr)); require(job.value!=nullptr,"CreateJobObject failed");
    Handle port(CreateIoCompletionPort(INVALID_HANDLE_VALUE,nullptr,0,1)); require(port.value!=nullptr,"CreateIoCompletionPort failed");
    JOBOBJECT_ASSOCIATE_COMPLETION_PORT association{};
    association.CompletionKey=job.value; association.CompletionPort=port.value;
    require(SetInformationJobObject(job.value,JobObjectAssociateCompletionPortInformation,&association,sizeof(association)),"Cannot attach job notifications");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_PROCESS_MEMORY|JOB_OBJECT_LIMIT_JOB_MEMORY;
    limits.ProcessMemoryLimit=limits.JobMemoryLimit=static_cast<SIZE_T>(options.memoryMiB*1024*1024);
    require(SetInformationJobObject(job.value,JobObjectExtendedLimitInformation,&limits,sizeof(limits)),"Cannot set job memory limit");
    auto out=outputFile(options.stdoutPath); auto err=outputFile(options.stderrPath);
    SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};
    Handle input(CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
    require(input.value!=INVALID_HANDLE_VALUE,"Cannot open NUL input");
    STARTUPINFOW startup{}; startup.cb=sizeof(startup); startup.dwFlags=STARTF_USESTDHANDLES;
    startup.hStdOutput=out.value; startup.hStdError=err.value; startup.hStdInput=input.value;
    std::wstring command;
    for(const auto& argument:options.command) { if(!command.empty()) command+=L' '; command+=quoted(argument); }
    PROCESS_INFORMATION process{};
    const auto start=std::chrono::steady_clock::now();
    require(CreateProcessW(options.command.front().c_str(),command.data(),nullptr,nullptr,TRUE,
        CREATE_SUSPENDED|CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process),"Cannot create workload");
    Handle child(process.hProcess),thread(process.hThread);
    if(!AssignProcessToJobObject(job.value,child.value)) {
        const auto error=GetLastError(); TerminateProcess(child.value,127); WaitForSingleObject(child.value,5000); SetLastError(error);
        require(false,"Cannot place workload in budget job");
    }
    const bool launchExpired=std::chrono::steady_clock::now()-start>=std::chrono::milliseconds(options.milliseconds);
    if(!launchExpired) require(ResumeThread(thread.value)!=static_cast<DWORD>(-1),"Cannot resume workload");
    std::string reason=launchExpired?"time_limit":"completed";
    DWORD childExit=STILL_ACTIVE;
    bool memoryViolation=false;
    auto drain=[&] {
        DWORD message=0; ULONG_PTR key=0; LPOVERLAPPED detail=nullptr;
        while(GetQueuedCompletionStatus(port.value,&message,&key,&detail,0)) {
            if(key==reinterpret_cast<ULONG_PTR>(job.value) &&
               (message==JOB_OBJECT_MSG_PROCESS_MEMORY_LIMIT || message==JOB_OBJECT_MSG_JOB_MEMORY_LIMIT)) memoryViolation=true;
        }
    };
    while(!launchExpired) {
        drain();
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
        require(QueryInformationJobObject(job.value,JobObjectBasicAccountingInformation,&accounting,sizeof(accounting),nullptr),"Cannot query job");
        if(memoryViolation) { reason="memory_limit"; break; }
        if(accounting.ActiveProcesses==0) break;
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
        if(elapsed>=static_cast<std::int64_t>(options.milliseconds)) {reason="time_limit"; break;}
        Sleep(static_cast<DWORD>(std::min<std::uint64_t>(10,options.milliseconds-static_cast<std::uint64_t>(elapsed))));
    }
    if(reason!="completed") {
        require(TerminateJobObject(job.value,reason=="time_limit"?124:125),"Cannot terminate exhausted job");
        const auto cleanupDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        for(;;) {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
            require(QueryInformationJobObject(job.value,JobObjectBasicAccountingInformation,&accounting,sizeof(accounting),nullptr),"Cannot confirm job cleanup");
            if(accounting.ActiveProcesses==0) break;
            if(std::chrono::steady_clock::now()>=cleanupDeadline) throw std::runtime_error("Workload termination did not finish within five seconds");
            Sleep(1);
        }
    }
    drain();
    if(reason=="completed" && memoryViolation) reason="memory_limit";
    require(GetExitCodeProcess(child.value,&childExit),"Cannot read child exit");
    if(reason=="completed" && childExit!=0) reason="child_failed";
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION measured{};
    require(QueryInformationJobObject(job.value,JobObjectExtendedLimitInformation,&measured,sizeof(measured),nullptr),"Cannot read peak memory");
    const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    std::ofstream status(options.status);
    status << "{\n  \"status\": \"" << reason << "\",\n  \"child_exit_code\": " << childExit
           << ",\n  \"limit_scope\": \"workload_process_tree\",\n  \"memory_metric\": \"committed_bytes\",\n  \"supervisor_included\": false,\n  \"timeout_poll_ms\": 10"
           << ",\n  \"elapsed_ms\": " << elapsed << ",\n  \"wall_limit_ms\": " << options.milliseconds
           << ",\n  \"commit_limit_bytes\": " << options.memoryMiB*1024*1024
           << ",\n  \"peak_job_commit_bytes\": " << measured.PeakJobMemoryUsed
           << ",\n  \"memory_limit_notification_observed\": " << (memoryViolation?"true":"false")
           << ",\n  \"fallback_used\": " << (reason=="completed"?"false":"true")
           << ",\n  \"fallback\": " << json(options.fallback.wstring()) << "\n}\n";
    status.flush(); if(!status) throw std::runtime_error("Cannot write supervisor status");
    std::cout << "Budget status: " << reason << "; elapsed " << elapsed << " ms; peak job commit " << measured.PeakJobMemoryUsed << " bytes\n";
    return reason=="completed"?0:reason=="time_limit"?124:reason=="memory_limit"?125:126;
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        const auto options=parse(argc,argv);
        try {return run(options);}
        catch(const std::exception& error) {
            // If status storage itself failed, retain the original diagnostic.
            try {pendingStatus(options,"setup_failed",error.what());} catch(...) {}
            throw;
        }
    }
    catch(const std::exception& error) {std::cerr << "Budget supervisor error: " << error.what() << '\n'; return 127;}
}
