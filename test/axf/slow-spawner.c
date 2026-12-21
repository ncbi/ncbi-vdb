/*
 * Cross-platform thread-spawn interposer (Windows, macOS, Linux).
 *
 * Makes thread creation return only after the new thread's start routine has
 * finished, or after SLOW_SPAWNER_MS milliseconds (default 1000), whichever
 * comes first.
 * This forces the interleaving in which ncbi-vdb's background reference loader
 * finishes a small reference before KThreadMake() returns to RefSeq load().
 * Threads that run longer than the timeout
 * (large references, long-lived service threads) just start late.
 *
 * Environment variables:
 *   SLOW_SPAWNER_MS   Timeout in milliseconds (default: 1000)
 *   SLOW_SPAWNER_LOG  If set, logs whether each thread finished or timed out
 */

#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef HANDLE(WINAPI* real_CreateThread_t)(
    LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE,
    LPVOID, DWORD, LPDWORD);

static real_CreateThread_t real_CreateThread = NULL;

struct trampoline {
    LPTHREAD_START_ROUTINE start;
    LPVOID arg;
    HANDLE finished;
};

static DWORD WINAPI run_then_signal(LPVOID p)
{
    struct trampoline* const t = (struct trampoline*)p;
    DWORD const result = t->start(t->arg);
    SetEvent(t->finished);
    /* t and t->finished are leaked intentionally:
       the creator may have timed out */
    return result;
}

static HANDLE WINAPI slow_CreateThread(
    LPSECURITY_ATTRIBUTES lpThreadAttributes,
    SIZE_T dwStackSize,
    LPTHREAD_START_ROUTINE lpStartAddress,
    LPVOID lpParameter,
    DWORD dwCreationFlags,
    LPDWORD lpThreadId)
{
    if (dwCreationFlags & CREATE_SUSPENDED) {
        return real_CreateThread(lpThreadAttributes, dwStackSize,
            lpStartAddress, lpParameter, dwCreationFlags, lpThreadId);
    }

    char const* const env = getenv("SLOW_SPAWNER_MS");
    DWORD const ms = env ? (DWORD)atol(env) : 1000;

    struct trampoline* const t = (struct trampoline*)malloc(sizeof(*t));
    if (!t) {
        return real_CreateThread(lpThreadAttributes, dwStackSize,
            lpStartAddress, lpParameter, dwCreationFlags, lpThreadId);
    }

    t->start = lpStartAddress;
    t->arg = lpParameter;
    t->finished = CreateEventA(NULL, TRUE, FALSE, NULL);

    HANDLE hThread = real_CreateThread(lpThreadAttributes, dwStackSize,
        run_then_signal, t, dwCreationFlags, lpThreadId);
    if (hThread != NULL) {
        DWORD const wait_rc = WaitForSingleObject(t->finished, ms);
        if (getenv("SLOW_SPAWNER_LOG")) {
            fprintf(stderr, "slow-spawner: thread %s\n",
                (wait_rc == WAIT_TIMEOUT)
                ? "still running at timeout"
                : "finished before CreateThread returned");
        }
    }
    return hThread;
}

static void hook_module_iat(HMODULE hMod)
{
    if (!hMod) return;
    BYTE* base = (BYTE*)hMod;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;

    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;

    DWORD import_rva = nt->OptionalHeader.DataDirectory
        [IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!import_rva) return;

    IMAGE_IMPORT_DESCRIPTOR* imp
        = (IMAGE_IMPORT_DESCRIPTOR*)(base + import_rva);
    for (; imp->Name; imp++) {
        const char* dll_name = (const char*)(base + imp->Name);
        if (_stricmp(dll_name, "kernel32.dll") != 0 &&
            _stricmp(dll_name, "api-ms-win-core-processthreads-l1-1-0.dll") != 0
            &&
            _stricmp(dll_name, "api-ms-win-core-processthreads-l1-1-1.dll") != 0
            )
        {
            continue;
        }

        IMAGE_THUNK_DATA* orig_thunk
            = (IMAGE_THUNK_DATA*)(base + imp->OriginalFirstThunk);
        IMAGE_THUNK_DATA* iat_thunk
            = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);

        for (; orig_thunk->u1.AddressOfData; orig_thunk++, iat_thunk++) {
            if (IMAGE_SNAP_BY_ORDINAL(orig_thunk->u1.Ordinal)) continue;

            IMAGE_IMPORT_BY_NAME* imp_name =
                (IMAGE_IMPORT_BY_NAME*)(base + orig_thunk->u1.AddressOfData);
            if (strcmp((const char*)imp_name->Name, "CreateThread") == 0) {
                DWORD old_protect;
                if (VirtualProtect(&iat_thunk->u1.Function, sizeof(ULONG_PTR),
                    PAGE_READWRITE, &old_protect)) {
                    iat_thunk->u1.Function = (ULONG_PTR)slow_CreateThread;
                    VirtualProtect(&iat_thunk->u1.Function, sizeof(ULONG_PTR),
                        old_protect, &old_protect);
                }
            }
        }
    }
}

__declspec(dllexport) void slow_spawner_init(void) {}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    (void)hinstDLL;
    (void)lpvReserved;
    if (fdwReason == DLL_PROCESS_ATTACH) {
        HMODULE k32 = GetModuleHandleA("kernel32.dll");
        real_CreateThread
            = (real_CreateThread_t)GetProcAddress(k32, "CreateThread");

        HMODULE mods[1024];
        DWORD needed = 0;
        if (EnumProcessModules(
            GetCurrentProcess(), mods, sizeof(mods), &needed))
        {
            DWORD count = needed / sizeof(HMODULE);
            for (DWORD i = 0; i < count; i++) {
                hook_module_iat(mods[i]);
            }
        }
    }
    return TRUE;
}

#elif defined(__APPLE__)

#include <dispatch/dispatch.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

struct trampoline {
    void* (*start)(void*);
    void* arg;
    dispatch_semaphore_t finished;
};

static void* run_then_signal(void* p)
{
    struct trampoline* const t = p;
    void* const result = t->start(t->arg);
    dispatch_semaphore_signal(t->finished);
    /* t is leaked:
       the creator may have timed out and must not free it under us */
    return result;
}

static int slow_pthread_create(pthread_t* thread, pthread_attr_t const* attr,
    void* (*start)(void*), void* arg)
{
    char const* const env = getenv("SLOW_SPAWNER_MS");
    long const ms = env ? atol(env) : 1000;
    struct trampoline* const t = malloc(sizeof(*t));
    int rc;

    if (t == NULL)
        return pthread_create(thread, attr, start, arg);
    t->start = start;
    t->arg = arg;
    t->finished = dispatch_semaphore_create(0);
    rc = pthread_create(thread, attr, run_then_signal, t);
    if (rc == 0) {
        long const timedOut = dispatch_semaphore_wait(
            t->finished, dispatch_time(DISPATCH_TIME_NOW, ms * NSEC_PER_MSEC));
        if (getenv("SLOW_SPAWNER_LOG"))
            fprintf(stderr, "slow-spawner: thread %s\n", timedOut
                ? "still running at timeout"
                : "finished before pthread_create returned");
    }
    return rc;
}

__attribute__((used)) static struct {
    void const* replacement;
    void const* replacee;
} interposers[] __attribute__((section("__DATA,__interpose"))) = {
    { (void const*)slow_pthread_create, (void const*)pthread_create },
};

#else /* Linux / POSIX */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

typedef int (*real_pthread_create_t)(pthread_t*, const pthread_attr_t*,
    void* (*)(void*), void*);

struct trampoline {
    void* (*start)(void*);
    void* arg;
    sem_t finished;
};

static void* run_then_signal(void* p)
{
    struct trampoline* const t = p;
    void* const result = t->start(t->arg);
    sem_post(&t->finished);
    /* t is leaked:
       the creator may have timed out and must not free it under us */
    return result;
}

int pthread_create(pthread_t* thread, const pthread_attr_t* attr,
    void* (*start)(void*), void* arg)
{
    static real_pthread_create_t real_pthread_create = NULL;
    if (!real_pthread_create) {
        real_pthread_create
            = (real_pthread_create_t)dlsym(RTLD_NEXT, "pthread_create");
    }

    char const* const env = getenv("SLOW_SPAWNER_MS");
    long const ms = env ? atol(env) : 1000;
    struct trampoline* const t = malloc(sizeof(*t));
    if (t == NULL)
        return real_pthread_create(thread, attr, start, arg);

    t->start = start;
    t->arg = arg;
    sem_init(&t->finished, 0, 0);

    int rc = real_pthread_create(thread, attr, run_then_signal, t);
    if (rc == 0) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += ms / 1000;
        ts.tv_nsec += (ms % 1000) * 1000000L;
        if (ts.tv_nsec >= 1000000000L) {
            ts.tv_sec += 1;
            ts.tv_nsec -= 1000000000L;
        }

        int wait_rc;
        while ((wait_rc = sem_timedwait(&t->finished, &ts)) == -1
            && errno == EINTR)
        {   continue; }

        int const timedOut = (wait_rc != 0);
        if (getenv("SLOW_SPAWNER_LOG"))
            fprintf(stderr, "slow-spawner: thread %s\n",
                timedOut ? "still running at timeout"
                : "finished before pthread_create returned");
    }
    return rc;
}

#endif
