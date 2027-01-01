#include <stddef.h>
#include <stdlib.h>

// Плагин собирается без libstdc++ (-nodefaultlibs), поэтому эти символы
// нужны свои: operator new/delete используются Dear ImGui и компилятором,
// __cxa_guard_* — локальные статические объекты в imgui_impl_win32.cpp,
// __register_frame_info/__deregister_frame_info — weak-ссылки из crtbegin.o
// (регистрация .eh_frame не нужна: исключения отключены, -fno-exceptions).

void* operator new(size_t size) { return malloc(size ? size : 1); }
void* operator new[](size_t size) { return malloc(size ? size : 1); }
void operator delete(void* ptr) { free(ptr); }
void operator delete[](void* ptr) { free(ptr); }
void operator delete(void* ptr, size_t) { free(ptr); }
void operator delete[](void* ptr, size_t) { free(ptr); }

extern "C" {

int __cxa_guard_acquire(unsigned long long* guard) {
    unsigned char* bytes = (unsigned char*)guard;
    if (bytes[0] & 0x80) {
        return 0;
    }
    bytes[0] = 1;
    return 1;
}

void __cxa_guard_release(unsigned long long* guard) {
    ((unsigned char*)guard)[0] = (unsigned char)0x80;
}

void __cxa_guard_abort(unsigned long long* guard) {
    ((unsigned char*)guard)[0] = 0;
}

void __register_frame_info(const void* begin, void* ob) {
    (void)begin;
    (void)ob;
}

void __deregister_frame_info(const void* begin) {
    (void)begin;
}

}
