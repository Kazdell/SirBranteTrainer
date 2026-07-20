#include "MonoResolver.h"
#include <iostream>

MonoResolver::MonoResolver() {}
MonoResolver::~MonoResolver() {
    DetachThread();
}

bool MonoResolver::InitializeModule() {
    hMonoModule = GetModuleHandleA("mono-2.0-bdwgc.dll");
    if (!hMonoModule) hMonoModule = GetModuleHandleA("mono.dll");
    
    if (!hMonoModule) {
        std::cerr << "[MonoResolver] CRITICAL: Mono module not found (Maybe IL2CPP or Packed?)\n";
        return false;
    }

    mono_domain_get = (mono_domain_get_t)GetProcAddress(hMonoModule, "mono_domain_get");
    mono_get_root_domain = (mono_get_root_domain_t)GetProcAddress(hMonoModule, "mono_get_root_domain");
    mono_thread_attach = (mono_thread_attach_t)GetProcAddress(hMonoModule, "mono_thread_attach");
    mono_thread_current = (mono_thread_current_t)GetProcAddress(hMonoModule, "mono_thread_current");
    mono_thread_detach = (mono_thread_detach_t)GetProcAddress(hMonoModule, "mono_thread_detach");
    mono_class_from_name = (mono_class_from_name_t)GetProcAddress(hMonoModule, "mono_class_from_name");
    mono_class_get_method_from_name = (mono_class_get_method_from_name_t)GetProcAddress(hMonoModule, "mono_class_get_method_from_name");
    mono_compile_method = (mono_compile_method_t)GetProcAddress(hMonoModule, "mono_compile_method");
    mono_method_get_flags = (mono_method_get_flags_t)GetProcAddress(hMonoModule, "mono_method_get_flags");
    mono_assembly_foreach = (mono_assembly_foreach_t)GetProcAddress(hMonoModule, "mono_assembly_foreach");
    mono_assembly_get_image = (mono_assembly_get_image_t)GetProcAddress(hMonoModule, "mono_assembly_get_image");
    mono_image_get_name = (mono_image_get_name_t)GetProcAddress(hMonoModule, "mono_image_get_name");

    return mono_domain_get && mono_class_from_name && mono_assembly_foreach;
}

bool MonoResolver::Init() { return InitializeModule(); }

extern void LogToFile(const std::string& msg);

void MonoResolver::AttachThread() {
    if (mono_thread_attach && mono_get_root_domain) {
        LogToFile("[MonoResolver] AttachThread: Getting root domain...");
        MonoDomain* domain = mono_get_root_domain();
        if (domain) {
            LogToFile("[MonoResolver] AttachThread: Force attaching domain...");
            mono_thread_attach(domain);
            LogToFile("[MonoResolver] AttachThread: Attached OK.");
        } else {
            LogToFile("[MonoResolver] AttachThread: Root domain is null!");
        }
    }
}

void MonoResolver::DetachThread() {
    if (mono_thread_current && mono_thread_detach) {
        MonoThread* currentThread = mono_thread_current();
        if (currentThread) {
            mono_thread_detach(currentThread);
        }
    }
}

struct AssemblySearchData {
    const char* targetName;
    MonoImage* resultImage;
    mono_assembly_get_image_t getImageFunc;
    mono_image_get_name_t getNameFunc;
};

static void AssemblyEnumerator(MonoAssembly* assembly, void* user_data) {
    AssemblySearchData* searchData = (AssemblySearchData*)user_data;
    if (searchData->resultImage != nullptr) return; 

    MonoImage* image = searchData->getImageFunc(assembly);
    if (image) {
        const char* name = searchData->getNameFunc(image);
        if (name) {
            char buf[256];
            sprintf_s(buf, "[MonoResolver] Found assembly: %s", name);
            LogToFile(buf);
            if (strcmp(name, searchData->targetName) == 0) {
                searchData->resultImage = image;
            }
        }
    }
}

MonoImage* MonoResolver::GetImageFromAssembly(const char* target_assembly_name) {
    if (!mono_assembly_foreach || !mono_assembly_get_image || !mono_image_get_name) {
        LogToFile("[MonoResolver] Missing assembly enumeration functions.");
        return nullptr;
    }
    
    LogToFile("[MonoResolver] GetImageFromAssembly: Calling AttachThread()...");
    AttachThread();
    
    LogToFile("[MonoResolver] GetImageFromAssembly: Calling mono_assembly_foreach...");
    AssemblySearchData searchData = { target_assembly_name, nullptr, mono_assembly_get_image, mono_image_get_name };
    mono_assembly_foreach(AssemblyEnumerator, &searchData);
    
    LogToFile("[MonoResolver] GetImageFromAssembly: Finished mono_assembly_foreach.");
    return searchData.resultImage;
}

void* MonoResolver::GetMethodAddress(MonoImage* image, const char* name_space, const char* class_name, const char* method_name, int param_count) {
    if (!image || !mono_class_from_name) return nullptr;
    
    AttachThread(); // TỔ B UNITY FIX: Wrap attach automatically
    
    MonoClass* klass = mono_class_from_name(image, name_space, class_name);
    if (klass) {
        MonoMethod* method = mono_class_get_method_from_name(klass, method_name, param_count);
        
        if (method && mono_compile_method) {
            if (mono_method_get_flags) {
                uint32_t flags = mono_method_get_flags(method, nullptr);
                // MONO_METHOD_ATTR_ABSTRACT = 0x0400, MONO_METHOD_ATTR_PINVOKE_IMPL = 0x2000
                if ((flags & 0x0400) || (flags & 0x2000)) {
                    std::cerr << "[MonoResolver] Prevented JIT Crash on Abstract/Interface method.\n";
                    return nullptr; 
                }
            }
            return mono_compile_method(method);
        }
    }
    return nullptr;
}
