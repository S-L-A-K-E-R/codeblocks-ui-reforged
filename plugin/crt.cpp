// One heap for everyone.
//
// Strings and windows created here are often freed inside Code::Blocks, and the other way
// round. That only works when both sides use the same allocator, so instead of trusting this
// DLL's own C runtime we look up which one codeblocks.dll was built with and use that.
#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <new>

namespace {

using Allocate = void* (*)(size_t);
using Release = void (*)(void*);
Allocate g_allocate = nullptr;
Release g_release = nullptr;

/// Address `module` imported for `function`, or nullptr.
void* ImportedBy(HMODULE module, const char* function)
{
    auto* base = reinterpret_cast<BYTE*>(module);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress)
        return nullptr;
    for (auto* import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); import->Name; ++import) {
        if (!import->OriginalFirstThunk)
            continue;
        auto* name = reinterpret_cast<IMAGE_THUNK_DATA*>(base + import->OriginalFirstThunk);
        auto* slot = reinterpret_cast<IMAGE_THUNK_DATA*>(base + import->FirstThunk);
        for (; name->u1.AddressOfData; ++name, ++slot)
            if (!IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal) &&
                strcmp(reinterpret_cast<const char*>(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + name->u1.AddressOfData)->Name), function) == 0)
                return reinterpret_cast<void*>(slot->u1.Function);
    }
    return nullptr;
}

void Resolve()
{
    void *allocate = nullptr, *release = nullptr;
    if (HMODULE host = GetModuleHandleW(L"codeblocks.dll")) {
        // Built against a shared libstdc++: use its operators. Otherwise the C runtime below it.
        allocate = ImportedBy(host, "_Znwy");
        release = ImportedBy(host, "_ZdlPv");
        if (!allocate || !release) {
            allocate = ImportedBy(host, "malloc");
            release = ImportedBy(host, "free");
        }
    }
    g_release = release && allocate ? reinterpret_cast<Release>(release) : &std::free;
    g_allocate = release && allocate ? reinterpret_cast<Allocate>(allocate) : &std::malloc;
}

void* Get(size_t size)
{
    if (!g_allocate)
        Resolve();
    void* memory = g_allocate(size ? size : 1);
    if (!memory)
        throw std::bad_alloc();
    return memory;
}

void Put(void* memory) noexcept
{
    if (!memory)
        return;
    if (!g_release)
        Resolve();
    g_release(memory);
}

} // namespace

void* operator new(size_t size) { return Get(size); }
void* operator new[](size_t size) { return Get(size); }
void operator delete(void* memory) noexcept { Put(memory); }
void operator delete[](void* memory) noexcept { Put(memory); }
void operator delete(void* memory, size_t) noexcept { Put(memory); }
void operator delete[](void* memory, size_t) noexcept { Put(memory); }
