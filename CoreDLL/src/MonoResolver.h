#pragma once
#include <windows.h>
#include <cstdint>   // uint32_t — must be explicit in VS 2026

// Forward declarations for Mono structures
typedef struct _MonoDomain MonoDomain;
typedef struct _MonoAssembly MonoAssembly;
typedef struct _MonoImage MonoImage;
typedef struct _MonoClass MonoClass;
typedef struct _MonoMethod MonoMethod;
typedef struct _MonoThread MonoThread;

// Mono API Typedefs
typedef MonoDomain* (*mono_domain_get_t)();
typedef MonoDomain* (*mono_get_root_domain_t)();
typedef MonoThread* (*mono_thread_attach_t)(MonoDomain* domain);
typedef MonoThread* (*mono_thread_current_t)();
typedef void (*mono_thread_detach_t)(MonoThread* thread); // Added
typedef MonoClass* (*mono_class_from_name_t)(MonoImage* image, const char* name_space, const char* name);
typedef MonoMethod* (*mono_class_get_method_from_name_t)(MonoClass* klass, const char* name, int param_count);
typedef void* (*mono_compile_method_t)(MonoMethod* method);
typedef uint32_t (*mono_method_get_flags_t)(MonoMethod* method, uint32_t* iflags); // Added
typedef void (*MonoAssemblyForeachFunc)(MonoAssembly* assembly, void* user_data);
typedef void (*mono_assembly_foreach_t)(MonoAssemblyForeachFunc func, void* user_data);
typedef MonoImage* (*mono_assembly_get_image_t)(MonoAssembly* assembly);
typedef const char* (*mono_image_get_name_t)(MonoImage* image);

class MonoResolver {
public:
    MonoResolver();
    ~MonoResolver();

    bool Init();
    bool IsInitialized() const { return hMonoModule != nullptr; }
    void AttachThread();
    void DetachThread();
    MonoImage* GetImageFromAssembly(const char* target_assembly_name);
    void* GetMethodAddress(MonoImage* image, const char* name_space, const char* class_name, const char* method_name, int param_count);

private:
    bool InitializeModule();

    HMODULE hMonoModule = nullptr;

    mono_domain_get_t mono_domain_get = nullptr;
    mono_get_root_domain_t mono_get_root_domain = nullptr;
    mono_thread_attach_t mono_thread_attach = nullptr;
    mono_thread_current_t mono_thread_current = nullptr;
    mono_thread_detach_t mono_thread_detach = nullptr;
    mono_class_from_name_t mono_class_from_name = nullptr;
    mono_class_get_method_from_name_t mono_class_get_method_from_name = nullptr;
    mono_compile_method_t mono_compile_method = nullptr;
    mono_method_get_flags_t mono_method_get_flags = nullptr;
    mono_assembly_foreach_t mono_assembly_foreach = nullptr;
    mono_assembly_get_image_t mono_assembly_get_image = nullptr;
    mono_image_get_name_t mono_image_get_name = nullptr;
};
