#pragma once
#include <windows.h>
#include <cstdint>
#include <cstddef>

// Offline prototype, not registered by the game. The owner must stop ALL
// consumers before arm/disarm/destruction: once RW, stores do not fault.
// Every CPU-visible alias of this backing region must be listed. Materialize
// must use a private renderer view and must not acquire this object's lock.
class AliasAccess {
public:
    using Materialize=bool(*)(void*);
    struct Stats {uint64_t read_faults=0,write_faults=0,materializations=0;bool written=false;};
private:
    void *views_[2]{};size_t bytes_=0;
    Materialize materialize_=nullptr;void *context_=nullptr;
    CRITICAL_SECTION lock_{};
    bool deferred_=false,armed_=false;
    Stats stats_{};
    static void protect_or_fail(void *p,size_t size,DWORD protection) {
        DWORD old;
        // Partial protection failure cannot be treated as tracked memory.
        if(!VirtualProtect(p,size,protection,&old))TerminateProcess(GetCurrentProcess(),96);
    }
public:
    AliasAccess(void *first,void *second,size_t bytes,Materialize materialize,void *context)
        :views_{first,second},bytes_(bytes),materialize_(materialize),context_(context) {
        SYSTEM_INFO info;GetSystemInfo(&info);
        if(!first||!second||first==second||!bytes||bytes%info.dwPageSize||
           uintptr_t(first)%info.dwPageSize||uintptr_t(second)%info.dwPageSize||!materialize)
            TerminateProcess(GetCurrentProcess(),96);
        InitializeCriticalSection(&lock_);
    }
    ~AliasAccess(){disarm();DeleteCriticalSection(&lock_);}
    AliasAccess(const AliasAccess&)=delete;
    AliasAccess& operator=(const AliasAccess&)=delete;
    void arm() { // externally quiescent; NOT safe against already-running stores
        EnterCriticalSection(&lock_);
        protect_or_fail(views_[0],bytes_,PAGE_NOACCESS);
        protect_or_fail(views_[1],bytes_,PAGE_NOACCESS);
        stats_={};deferred_=true;armed_=true;
        LeaveCriticalSection(&lock_);
    }
    void disarm() { // externally quiescent; no pending consumer requests
        EnterCriticalSection(&lock_);
        if(armed_){protect_or_fail(views_[0],bytes_,PAGE_READWRITE);protect_or_fail(views_[1],bytes_,PAGE_READWRITE);}
        armed_=false;LeaveCriticalSection(&lock_);
    }
    Stats stats() {EnterCriticalSection(&lock_);auto result=stats_;LeaveCriticalSection(&lock_);return result;}
    LONG fault(const EXCEPTION_RECORD &e) {
        if(e.ExceptionCode!=EXCEPTION_ACCESS_VIOLATION||e.NumberParameters<2||e.ExceptionInformation[0]>1)
            return EXCEPTION_CONTINUE_SEARCH;
        uintptr_t address=e.ExceptionInformation[1];bool ours=false;
        for(void *view:views_)if(address>=uintptr_t(view)&&address-uintptr_t(view)<bytes_)ours=true;
        if(!ours)return EXCEPTION_CONTINUE_SEARCH;
        EnterCriticalSection(&lock_);
        if(!armed_){LeaveCriticalSection(&lock_);return EXCEPTION_CONTINUE_SEARCH;}
        if(deferred_) {
            // Must complete before exposing either alias. Renderer service uses
            // its own view; no unprotected guest-alias window is opened.
            if(!materialize_(context_)){LeaveCriticalSection(&lock_);return EXCEPTION_CONTINUE_SEARCH;}
            ++stats_.materializations;deferred_=false;
        }
        const bool write=e.ExceptionInformation[0]==1;
        if(write){++stats_.write_faults;stats_.written=true;}else ++stats_.read_faults;
        DWORD protection=stats_.written?PAGE_READWRITE:PAGE_READONLY;
        protect_or_fail(views_[0],bytes_,protection);
        protect_or_fail(views_[1],bytes_,protection);
        LeaveCriticalSection(&lock_);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
};
