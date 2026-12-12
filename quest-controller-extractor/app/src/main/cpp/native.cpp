#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <jni.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {
std::string code(XrResult r) { return std::to_string(static_cast<int>(r)); }
std::string safeName(const std::string& input) {
    std::string out;
    for (char c : input) {
        if (std::isalnum(static_cast<unsigned char>(c))) out.push_back(c);
        else out.push_back('_');
    }
    if (out.size() > 70) out.resize(70);
    return out.empty() ? "unnamed" : out;
}
bool hasExt(const std::vector<XrExtensionProperties>& props, const char* name) {
    for (const auto& p: props) if (strcmp(p.extensionName, name) == 0) return true;
    return false;
}
std::string probe(JNIEnv* env, jobject activity, const std::string& directory) {
    std::ostringstream log;
    JavaVM* vm = nullptr;
    env->GetJavaVM(&vm);
    // The official Android OpenXR loader requires JNI initialization.
    PFN_xrInitializeLoaderKHR init = nullptr;
    XrResult r = xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR",
                                       reinterpret_cast<PFN_xrVoidFunction*>(&init));
    if (XR_SUCCEEDED(r) && init) {
        XrLoaderInitInfoAndroidKHR loader{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
        loader.applicationVM = vm;
        loader.applicationContext = activity;
        r = init(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loader));
        log << "xrInitializeLoaderKHR: " << code(r) << "\n";
        if (XR_FAILED(r)) return log.str();
    } else {
        log << "Loader init entry unavailable: " << code(r) << "\n";
    }

    uint32_t count = 0;
    r = xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr);
    if (XR_FAILED(r)) { log << "Enumerate extensions failed: " << code(r); return log.str(); }
    std::vector<XrExtensionProperties> extensions(count);
    for (auto& prop: extensions) prop.type = XR_TYPE_EXTENSION_PROPERTIES;
    r = xrEnumerateInstanceExtensionProperties(nullptr, count, &count, extensions.data());
    if (XR_FAILED(r)) { log << "Enumerate extensions failed: " << code(r); return log.str(); }
    const char* mandatory[] = {
        XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
        XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME,
        XR_FB_RENDER_MODEL_EXTENSION_NAME
    };
    for (auto* ext: mandatory) {
        bool found = hasExt(extensions, ext);
        log << ext << ": " << (found ? "yes" : "NO") << "\n";
        if (!found) { log << "Required extension unsupported. No extraction attempted."; return log.str(); }
    }
    XrInstanceCreateInfoAndroidKHR androidInfo{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
    androidInfo.applicationVM = vm;
    androidInfo.applicationActivity = activity;
    XrInstanceCreateInfo createInfo{XR_TYPE_INSTANCE_CREATE_INFO};
    createInfo.next = &androidInfo;
    std::strncpy(createInfo.applicationInfo.applicationName, "Quest Controller Extractor",
                 XR_MAX_APPLICATION_NAME_SIZE - 1);
    std::strncpy(createInfo.applicationInfo.engineName, "native-probe",
                 XR_MAX_ENGINE_NAME_SIZE - 1);
    createInfo.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
    createInfo.enabledExtensionCount = 3;
    createInfo.enabledExtensionNames = mandatory;
    XrInstance instance = XR_NULL_HANDLE;
    r = xrCreateInstance(&createInfo, &instance);
    log << "xrCreateInstance: " << code(r) << "\n";
    if (XR_FAILED(r)) return log.str();

    XrSession session = XR_NULL_HANDLE;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLContext context = EGL_NO_CONTEXT;
    EGLSurface surface = EGL_NO_SURFACE;
    auto cleanup = [&] {
        if (session != XR_NULL_HANDLE) xrDestroySession(session);
        if (instance != XR_NULL_HANDLE) xrDestroyInstance(instance);
        if (display != EGL_NO_DISPLAY) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
            if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
            eglTerminate(display);
        }
    };
    do {
        XrSystemGetInfo systemInfo{XR_TYPE_SYSTEM_GET_INFO};
        systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XrSystemId systemId = XR_NULL_SYSTEM_ID;
        r = xrGetSystem(instance, &systemInfo, &systemId);
        log << "xrGetSystem: " << code(r) << "\n";
        if (XR_FAILED(r)) break;

        PFN_xrGetOpenGLESGraphicsRequirementsKHR requirements = nullptr;
        r = xrGetInstanceProcAddr(instance, "xrGetOpenGLESGraphicsRequirementsKHR",
                                  reinterpret_cast<PFN_xrVoidFunction*>(&requirements));
        if (XR_FAILED(r) || !requirements) {
            log << "Graphics requirements function failed: " << code(r) << "\n"; break;
        }
        XrGraphicsRequirementsOpenGLESKHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
        r = requirements(instance, systemId, &req);
        log << "Graphics requirements: " << code(r) << "\n";
        if (XR_FAILED(r)) break;

        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
            log << "eglInitialize failed\n"; break;
        }
        EGLint attribs[] = {
            EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_NONE
        };
        EGLConfig config = nullptr;
        EGLint configs = 0;
        if (!eglChooseConfig(display, attribs, &config, 1, &configs) || configs == 0) {
            log << "eglChooseConfig failed\n"; break;
        }
        eglBindAPI(EGL_OPENGL_ES_API);
        EGLint ctxAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttrs);
        EGLint surfAttrs[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
        surface = eglCreatePbufferSurface(display, config, surfAttrs);
        if (context == EGL_NO_CONTEXT || surface == EGL_NO_SURFACE ||
            !eglMakeCurrent(display, surface, surface, context)) {
            log << "EGL context setup failed\n"; break;
        }
        XrGraphicsBindingOpenGLESAndroidKHR binding{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
        binding.display = display;
        binding.config = config;
        binding.context = context;
        XrSessionCreateInfo sessionInfo{XR_TYPE_SESSION_CREATE_INFO};
        sessionInfo.next = &binding;
        sessionInfo.systemId = systemId;
        r = xrCreateSession(instance, &sessionInfo, &session);
        log << "xrCreateSession: " << code(r) << "\n";
        if (XR_FAILED(r)) break;

        PFN_xrEnumerateRenderModelPathsFB enumerate = nullptr;
        PFN_xrGetRenderModelPropertiesFB properties = nullptr;
        PFN_xrLoadRenderModelFB load = nullptr;
        r = xrGetInstanceProcAddr(instance, "xrEnumerateRenderModelPathsFB",
                                  reinterpret_cast<PFN_xrVoidFunction*>(&enumerate));
        if (XR_FAILED(r) || !enumerate) { log << "Model enumeration unavailable: " << code(r); break; }
        r = xrGetInstanceProcAddr(instance, "xrGetRenderModelPropertiesFB",
                                  reinterpret_cast<PFN_xrVoidFunction*>(&properties));
        if (XR_FAILED(r) || !properties) { log << "Model properties unavailable: " << code(r); break; }
        r = xrGetInstanceProcAddr(instance, "xrLoadRenderModelFB",
                                  reinterpret_cast<PFN_xrVoidFunction*>(&load));
        if (XR_FAILED(r) || !load) { log << "Model loader unavailable: " << code(r); break; }

        uint32_t n = 0;
        r = enumerate(session, 0, &n, nullptr);
        log << "Model path enumeration: " << code(r) << ", count=" << n << "\n";
        if (XR_FAILED(r) || n == 0 || n > 100) break;
        std::vector<XrRenderModelPathInfoFB> paths(n);
        for (auto& item: paths) item.type = XR_TYPE_RENDER_MODEL_PATH_INFO_FB;
        r = enumerate(session, n, &n, paths.data());
        if (XR_FAILED(r)) { log << "Path retrieval failed: " << code(r); break; }
        int saved = 0;
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t chars = 0;
            std::string name = "model_" + std::to_string(i);
            if (XR_SUCCEEDED(xrPathToString(instance, paths[i].path, 0, &chars, nullptr)) &&
                chars > 0 && chars < 2048) {
                std::vector<char> pathChars(chars);
                if (XR_SUCCEEDED(xrPathToString(instance, paths[i].path, chars, &chars, pathChars.data())))
                    name = pathChars.data();
            }
            XrRenderModelPropertiesFB prop{XR_TYPE_RENDER_MODEL_PROPERTIES_FB};
            r = properties(session, paths[i].path, &prop);
            log << "[" << i << "] " << name << " properties=" << code(r) << "\n";
            if (XR_FAILED(r) || prop.modelKey == XR_NULL_RENDER_MODEL_KEY_FB) continue;
            XrRenderModelLoadInfoFB info{XR_TYPE_RENDER_MODEL_LOAD_INFO_FB};
            info.modelKey = prop.modelKey;
            XrRenderModelBufferFB buffer{XR_TYPE_RENDER_MODEL_BUFFER_FB};
            r = load(session, &info, &buffer);
            if (XR_FAILED(r) || buffer.bufferCountOutput == 0 || buffer.bufferCountOutput > 100000000) {
                log << "  size request: " << code(r) << "\n"; continue;
            }
            std::vector<uint8_t> bytes(buffer.bufferCountOutput);
            buffer.bufferCapacityInput = static_cast<uint32_t>(bytes.size());
            buffer.buffer = bytes.data();
            r = load(session, &info, &buffer);
            if (XR_FAILED(r)) { log << "  load failed: " << code(r) << "\n"; continue; }
            if (buffer.bufferCountOutput < 12 || std::memcmp(bytes.data(), "glTF", 4) != 0) {
                log << "  returned data was not a GLB\n"; continue;
            }
            std::string filename = directory + "/" + std::to_string(i) + "_" + safeName(name) + ".glb";
            std::ofstream file(filename, std::ios::binary);
            file.write(reinterpret_cast<const char*>(bytes.data()), buffer.bufferCountOutput);
            if (file.good()) { ++saved; log << "  SAVED " << filename << "\n"; }
            else log << "  write failed " << filename << "\n";
        }
        log << "Saved GLB models: " << saved << "\n";
    } while (false);
    cleanup();
    return log.str();
}
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_jad_questextractor_MainActivity_extract(JNIEnv* env, jobject, jobject activity, jstring directory) {
    const char* path = env->GetStringUTFChars(directory, nullptr);
    std::string result = probe(env, activity, path);
    env->ReleaseStringUTFChars(directory, path);
    return env->NewStringUTF(result.c_str());
}
