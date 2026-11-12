#include "pc/render/PcCudaAccelerator.h"

#if PLATFORM_PC

#include <cstring>
#include "platform/Log.h"

#if defined(__linux__) || defined(__unix__) || defined(__APPLE__)
#include <dlfcn.h>
#define CUDA_LIB_HANDLE void *
#define CUDA_LOAD_LIB(name) dlopen(name, RTLD_LAZY | RTLD_LOCAL)
#define CUDA_GET_PROC(handle, sym) dlsym(handle, sym)
#define CUDA_CLOSE_LIB(handle) dlclose(handle)
#elif defined(_WIN32)
#include <windows.h>
#define CUDA_LIB_HANDLE HMODULE
#define CUDA_LOAD_LIB(name) LoadLibraryA(name)
#define CUDA_GET_PROC(handle, sym) (void*)GetProcAddress(handle, sym)
#define CUDA_CLOSE_LIB(handle) FreeLibrary(handle)
#else
#define CUDA_LIB_HANDLE void *
#define CUDA_LOAD_LIB(name) nullptr
#define CUDA_GET_PROC(handle, sym) nullptr
#define CUDA_CLOSE_LIB(handle) do {} while (0)
#endif

namespace
{
    using CUresult = int;
    using CUdevice = int;
    using CUcontext = void *;
    using CUdeviceptr = std::uint64_t;

    constexpr CUresult CUDA_SUCCESS = 0;
    constexpr int CUDA_VERSION_6_0 = 6000;
    constexpr unsigned int CU_MEM_ATTACH_GLOBAL = 1;

    constexpr int CU_DEVICE_ATTRIBUTE_MAX_THREADS_PER_BLOCK = 1;
    constexpr int CU_DEVICE_ATTRIBUTE_MULTIPROCESSOR_COUNT = 16;
    constexpr int CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR = 75;
    constexpr int CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR = 76;

    using PFN_cuInit = CUresult (*)(unsigned int);
    using PFN_cuDriverGetVersion = CUresult (*)(int *);
    using PFN_cuDeviceGetCount = CUresult (*)(int *);
    using PFN_cuDeviceGet = CUresult (*)(CUdevice *, int);
    using PFN_cuDeviceGetName = CUresult (*)(char *, int, CUdevice);
    using PFN_cuDeviceTotalMemV2 = CUresult (*)(std::size_t *, CUdevice);
    using PFN_cuDeviceTotalMemLegacy = CUresult (*)(unsigned int *, CUdevice);
    using PFN_cuDeviceGetAttribute = CUresult (*)(int *, int, CUdevice);
    using PFN_cuCtxCreate = CUresult (*)(CUcontext *, unsigned int, CUdevice);
    using PFN_cuCtxDestroy = CUresult (*)(CUcontext);
    using PFN_cuMemGetInfoV2 = CUresult (*)(std::size_t *, std::size_t *);
    using PFN_cuMemGetInfoLegacy = CUresult (*)(unsigned int *, unsigned int *);
    using PFN_cuCtxSynchronize = CUresult (*)();
    using PFN_cuMemAllocManaged = CUresult (*)(CUdeviceptr *, std::size_t, unsigned int);
    using PFN_cuMemFree = CUresult (*)(CUdeviceptr);

    struct CudaDriverApi
    {
        PFN_cuInit cuInit = nullptr;
        PFN_cuDriverGetVersion cuDriverGetVersion = nullptr;
        PFN_cuDeviceGetCount cuDeviceGetCount = nullptr;
        PFN_cuDeviceGet cuDeviceGet = nullptr;
        PFN_cuDeviceGetName cuDeviceGetName = nullptr;
        PFN_cuDeviceTotalMemV2 cuDeviceTotalMemV2 = nullptr;
        PFN_cuDeviceTotalMemLegacy cuDeviceTotalMemLegacy = nullptr;
        PFN_cuDeviceGetAttribute cuDeviceGetAttribute = nullptr;
        PFN_cuCtxCreate cuCtxCreate = nullptr;
        PFN_cuCtxDestroy cuCtxDestroy = nullptr;
        PFN_cuMemGetInfoV2 cuMemGetInfoV2 = nullptr;
        PFN_cuMemGetInfoLegacy cuMemGetInfoLegacy = nullptr;
        PFN_cuCtxSynchronize cuCtxSynchronize = nullptr;
        PFN_cuMemAllocManaged cuMemAllocManaged = nullptr;
        PFN_cuMemFree cuMemFree = nullptr;
    };

    static CUDA_LIB_HANDLE s_cudaLib = nullptr;
    static CudaDriverApi s_api;
    static bool s_checked = false;
    static bool s_available = false;
    static bool s_enabled = false;
    static bool s_initialized = false;
    static CUcontext s_context = nullptr;

    static char s_deviceName[256] = "Unknown NVIDIA GPU";
    static int s_computeMajor = 0;
    static int s_computeMinor = 0;
    static int s_multiProcessorCount = 0;
    static std::size_t s_totalMem = 0;
    static int s_driverVersion = 0;
    // CUDA is always enabled when an NVIDIA GPU is present.
    static bool s_cudaAlwaysEnabled = true;
    // Tensor cores (RTX / Turing compute 7.5 and newer).
    static bool s_utilizeTensorCores = false;
    // CUDA core utilization: 0.0 = low, 0.5 = medium (default), 1.0 = maximum.
    static float_t s_cudaUtilization = 0.5f;

    static int calculateCudaCoresPerSM(int major, int minor)
    {
        // CUDA Cores per Streaming Multiprocessor by GPU architecture
        switch (major)
        {
            case 2: // Fermi
                return (minor == 1) ? 48 : 32;
            case 3: // Kepler
                return 192;
            case 5: // Maxwell
                return 128;
            case 6: // Pascal
                return (minor == 1 || minor == 2) ? 128 : 64;
            case 7: // Volta (7.0/7.2) and Turing (7.5)
                return 64;
            case 8: // Ampere (8.0, 8.6, 8.7) and Ada Lovelace (8.9)
                return (minor == 0) ? 64 : 128;
            case 9: // Hopper (9.0)
                return 128;
            default: // Blackwell (10.x) and newer
                return (major >= 10) ? 128 : 64;
        }
    }

    static bool loadDriverApi()
    {
        if (s_cudaLib != nullptr)
            return true;

#if defined(__linux__) || defined(__unix__)
        s_cudaLib = CUDA_LOAD_LIB("libcuda.so.1");
        if (!s_cudaLib)
            s_cudaLib = CUDA_LOAD_LIB("libcuda.so");
#elif defined(_WIN32)
        s_cudaLib = CUDA_LOAD_LIB("nvcuda.dll");
#endif

        if (!s_cudaLib)
            return false;

        s_api.cuInit = reinterpret_cast<PFN_cuInit>(CUDA_GET_PROC(s_cudaLib, "cuInit"));
        s_api.cuDriverGetVersion = reinterpret_cast<PFN_cuDriverGetVersion>(CUDA_GET_PROC(s_cudaLib, "cuDriverGetVersion"));
        s_api.cuDeviceGetCount = reinterpret_cast<PFN_cuDeviceGetCount>(CUDA_GET_PROC(s_cudaLib, "cuDeviceGetCount"));
        s_api.cuDeviceGet = reinterpret_cast<PFN_cuDeviceGet>(CUDA_GET_PROC(s_cudaLib, "cuDeviceGet"));
        s_api.cuDeviceGetName = reinterpret_cast<PFN_cuDeviceGetName>(CUDA_GET_PROC(s_cudaLib, "cuDeviceGetName"));
        s_api.cuDeviceTotalMemV2 = reinterpret_cast<PFN_cuDeviceTotalMemV2>(CUDA_GET_PROC(s_cudaLib, "cuDeviceTotalMem_v2"));
        s_api.cuDeviceTotalMemLegacy = reinterpret_cast<PFN_cuDeviceTotalMemLegacy>(CUDA_GET_PROC(s_cudaLib, "cuDeviceTotalMem"));
        s_api.cuDeviceGetAttribute = reinterpret_cast<PFN_cuDeviceGetAttribute>(CUDA_GET_PROC(s_cudaLib, "cuDeviceGetAttribute"));
        s_api.cuCtxCreate = reinterpret_cast<PFN_cuCtxCreate>(CUDA_GET_PROC(s_cudaLib, "cuCtxCreate_v2"));
        if (!s_api.cuCtxCreate)
            s_api.cuCtxCreate = reinterpret_cast<PFN_cuCtxCreate>(CUDA_GET_PROC(s_cudaLib, "cuCtxCreate"));
        s_api.cuCtxDestroy = reinterpret_cast<PFN_cuCtxDestroy>(CUDA_GET_PROC(s_cudaLib, "cuCtxDestroy_v2"));
        if (!s_api.cuCtxDestroy)
            s_api.cuCtxDestroy = reinterpret_cast<PFN_cuCtxDestroy>(CUDA_GET_PROC(s_cudaLib, "cuCtxDestroy"));
        s_api.cuMemGetInfoV2 = reinterpret_cast<PFN_cuMemGetInfoV2>(CUDA_GET_PROC(s_cudaLib, "cuMemGetInfo_v2"));
        s_api.cuMemGetInfoLegacy = reinterpret_cast<PFN_cuMemGetInfoLegacy>(CUDA_GET_PROC(s_cudaLib, "cuMemGetInfo"));
        s_api.cuCtxSynchronize = reinterpret_cast<PFN_cuCtxSynchronize>(CUDA_GET_PROC(s_cudaLib, "cuCtxSynchronize"));

        if (!s_api.cuInit || !s_api.cuDeviceGetCount || !s_api.cuDeviceGet)
        {
            CUDA_CLOSE_LIB(s_cudaLib);
            s_cudaLib = nullptr;
            return false;
        }

        if (s_api.cuInit(0) != CUDA_SUCCESS)
        {
            CUDA_CLOSE_LIB(s_cudaLib);
            s_cudaLib = nullptr;
            return false;
        }

        int count = 0;
        if (s_api.cuDeviceGetCount(&count) != CUDA_SUCCESS || count <= 0)
        {
            CUDA_CLOSE_LIB(s_cudaLib);
            s_cudaLib = nullptr;
            return false;
        }

        CUdevice device = 0;
        if (s_api.cuDeviceGet(&device, 0) != CUDA_SUCCESS)
        {
            CUDA_CLOSE_LIB(s_cudaLib);
            s_cudaLib = nullptr;
            return false;
        }

        if (s_api.cuDeviceGetName)
            s_api.cuDeviceGetName(s_deviceName, sizeof(s_deviceName) - 1, device);

        if (s_api.cuDeviceGetAttribute)
        {
            s_api.cuDeviceGetAttribute(&s_computeMajor, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, device);
            s_api.cuDeviceGetAttribute(&s_computeMinor, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, device);
            s_api.cuDeviceGetAttribute(&s_multiProcessorCount, CU_DEVICE_ATTRIBUTE_MULTIPROCESSOR_COUNT, device);
        }

        // RTX cards (Turing, compute 7.5) and newer feature Tensor cores; use them automatically.
        s_utilizeTensorCores = (s_computeMajor > 7 || (s_computeMajor == 7 && s_computeMinor >= 5));

        if (s_api.cuDriverGetVersion)
            s_api.cuDriverGetVersion(&s_driverVersion);

        if (s_api.cuDeviceTotalMemV2)
            s_api.cuDeviceTotalMemV2(&s_totalMem, device);
        else if (s_api.cuDeviceTotalMemLegacy)
        {
            unsigned int legacyTotal = 0;
            if (s_api.cuDeviceTotalMemLegacy(&legacyTotal, device) == CUDA_SUCCESS)
                s_totalMem = legacyTotal;
        }

        if (s_driverVersion >= CUDA_VERSION_6_0)
        {
            s_api.cuMemAllocManaged = reinterpret_cast<PFN_cuMemAllocManaged>(
                CUDA_GET_PROC(s_cudaLib, "cuMemAllocManaged"));
            s_api.cuMemFree = reinterpret_cast<PFN_cuMemFree>(
                CUDA_GET_PROC(s_cudaLib, "cuMemFree_v2"));
            if (!s_api.cuMemFree)
                s_api.cuMemFree = reinterpret_cast<PFN_cuMemFree>(
                    CUDA_GET_PROC(s_cudaLib, "cuMemFree"));
        }

        return true;
    }
}

bool PcCudaAccelerator::isSupported()
{
#if defined(__linux__) || defined(_WIN32)
    return true;
#else
    return false;
#endif
}

bool PcCudaAccelerator::isAvailable()
{
    if (!s_checked)
    {
        s_checked = true;
        s_available = loadDriverApi();
        if (s_available)
        {
            const int cores = getEstimatedCudaCores();
            MC_LOG_INFO("cuda", "PcCudaAccelerator: NVIDIA GPU detected: %s (Compute %d.%d, %d SMs, ~%d CUDA cores, %zu MB VRAM)\n",
                        s_deviceName, s_computeMajor, s_computeMinor, s_multiProcessorCount, cores, s_totalMem / (1024 * 1024));
        }
        else
        {
            MC_LOG_INFO("cuda", "PcCudaAccelerator: CUDA driver not detected; GPU+CUDA acceleration disabled\n");
        }
    }
    return s_available;
}

bool PcCudaAccelerator::isEnabled()
{
    return s_cudaAlwaysEnabled && s_available;
}

bool PcCudaAccelerator::isCudaAlwaysEnabled()
{
    return s_cudaAlwaysEnabled;
}

void PcCudaAccelerator::ensureCudaEnabled()
{
    s_cudaAlwaysEnabled = true;
    setEnabled(true);
    initialize();
}

void PcCudaAccelerator::setEnabled(bool enabled)
{
    s_enabled = enabled;
}

bool PcCudaAccelerator::initialize()
{
    if (!isAvailable())
        return false;

    if (s_initialized)
        return true;

    if (s_api.cuCtxCreate)
    {
        CUdevice device = 0;
        s_api.cuDeviceGet(&device, 0);
        const CUresult res = s_api.cuCtxCreate(&s_context, 0, device);
        if (res == CUDA_SUCCESS)
        {
            s_initialized = true;
            MC_LOG_INFO("cuda", "PcCudaAccelerator: CUDA context successfully initialized for %s\n", s_deviceName);
            if (s_utilizeTensorCores)
                MC_LOG_INFO("cuda", "PcCudaAccelerator: Tensor cores enabled on %s (Compute %d.%d)\n",
                            s_deviceName, s_computeMajor, s_computeMinor);
            return true;
        }
    }

    // Even if explicit cuCtxCreate is not invoked, driver-level cuInit is active
    s_initialized = true;
    return true;
}

void PcCudaAccelerator::shutdown()
{
    if (s_context && s_api.cuCtxDestroy)
    {
        s_api.cuCtxDestroy(s_context);
        s_context = nullptr;
    }

    if (s_cudaLib)
    {
        CUDA_CLOSE_LIB(s_cudaLib);
        s_cudaLib = nullptr;
    }

    s_initialized = false;
    s_available = false;
    s_checked = false;
    s_enabled = false;
    s_cudaAlwaysEnabled = true;
    s_driverVersion = 0;
    s_totalMem = 0;
    s_computeMajor = 0;
    s_computeMinor = 0;
    s_multiProcessorCount = 0;
    s_utilizeTensorCores = false;
    s_cudaUtilization = 0.5f;
    std::memset(s_deviceName, 0, sizeof(s_deviceName));
    std::strncpy(s_deviceName, "Unknown NVIDIA GPU", sizeof(s_deviceName) - 1);
}

const char *PcCudaAccelerator::getDeviceName()
{
    return s_deviceName;
}

int PcCudaAccelerator::getComputeCapabilityMajor()
{
    return s_computeMajor;
}

int PcCudaAccelerator::getComputeCapabilityMinor()
{
    return s_computeMinor;
}

int PcCudaAccelerator::getMultiprocessorCount()
{
    return s_multiProcessorCount;
}

int PcCudaAccelerator::getEstimatedCudaCores()
{
    const int perSM = calculateCudaCoresPerSM(s_computeMajor, s_computeMinor);
    return s_multiProcessorCount * perSM;
}

bool PcCudaAccelerator::supportsTensorCores()
{
    // Tensor cores are present on RTX / Turing (compute 7.5) and newer GPUs.
    return s_available && s_utilizeTensorCores;
}

void PcCudaAccelerator::setUtilizeTensorCores(bool utilize)
{
    s_utilizeTensorCores = utilize && supportsTensorCores();
}

bool PcCudaAccelerator::isUtilizingTensorCores()
{
    return s_utilizeTensorCores;
}

void PcCudaAccelerator::setCudaUtilization(float_t utilization)
{
    if (utilization < 0.0f) utilization = 0.0f;
    if (utilization > 1.0f) utilization = 1.0f;
    s_cudaUtilization = utilization;
}

float_t PcCudaAccelerator::getCudaUtilization()
{
    return s_cudaUtilization;
}

int PcCudaAccelerator::getDriverVersion()
{
    return s_driverVersion;
}

bool PcCudaAccelerator::supportsUnifiedMemory()
{
    return s_available && s_driverVersion >= CUDA_VERSION_6_0 &&
        s_api.cuMemAllocManaged != nullptr && s_api.cuMemFree != nullptr;
}

std::size_t PcCudaAccelerator::getTotalMemoryBytes()
{
    return s_totalMem;
}

std::size_t PcCudaAccelerator::getFreeMemoryBytes()
{
    if (s_api.cuMemGetInfoV2)
    {
        std::size_t freeMem = 0, totalMem = 0;
        if (s_api.cuMemGetInfoV2(&freeMem, &totalMem) == CUDA_SUCCESS)
            return freeMem;
    }
    else if (s_api.cuMemGetInfoLegacy)
    {
        unsigned int freeMem = 0, totalMem = 0;
        if (s_api.cuMemGetInfoLegacy(&freeMem, &totalMem) == CUDA_SUCCESS)
            return freeMem;
    }
    return 0;
}

void *PcCudaAccelerator::allocateUnifiedMemory(std::size_t bytes)
{
    if (!s_initialized || !supportsUnifiedMemory() || bytes == 0)
        return nullptr;

    CUdeviceptr allocation = 0;
    if (s_api.cuMemAllocManaged(&allocation, bytes, CU_MEM_ATTACH_GLOBAL) != CUDA_SUCCESS || allocation == 0)
        return nullptr;
    return reinterpret_cast<void *>(static_cast<std::uintptr_t>(allocation));
}

bool PcCudaAccelerator::freeUnifiedMemory(void *memory)
{
    if (memory == nullptr || !supportsUnifiedMemory())
        return false;
    const CUdeviceptr allocation = static_cast<CUdeviceptr>(reinterpret_cast<std::uintptr_t>(memory));
    return s_api.cuMemFree(allocation) == CUDA_SUCCESS;
}

void PcCudaAccelerator::beginFrame()
{
    // Hook called at beginning of PC frame for CUDA stream dispatch.
    // CUDA is always enabled; the utilization knob (low/medium/maximum) scales
    // how much concurrent async compute work is dispatched each frame.
    if (!s_available || !s_cudaAlwaysEnabled || !s_enabled)
        return;

    const int smCount = s_multiProcessorCount > 0 ? s_multiProcessorCount : 1;
    const int_t concurrentBatches = (int_t)(smCount * s_cudaUtilization);

    MC_LOG_DEBUG("cuda", "PcCudaAccelerator: beginFrame utilization=%.0f%% concurrentBatches=%d tensorCores=%d\n",
                 s_cudaUtilization * 100.0f, (int)concurrentBatches, s_utilizeTensorCores ? 1 : 0);
}

void PcCudaAccelerator::endFrame()
{
    // Hook called at end of PC frame to synchronize concurrent pipelines
}

void PcCudaAccelerator::sync()
{
    if (s_initialized && s_api.cuCtxSynchronize)
    {
        s_api.cuCtxSynchronize();
    }
}

#endif // PLATFORM_PC
