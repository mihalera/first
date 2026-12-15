#include "GUI/RenderBackend.h"

using j37::render::Backend;

static_assert (j37::render::allBackends.size() == 9);
static_assert (j37::render::backendChoiceId (Backend::autoDetect) == 1);
static_assert (j37::render::backendChoiceId (Backend::openGL) == 2);
static_assert (j37::render::backendChoiceId (Backend::vulkan) == 3);
static_assert (j37::render::backendChoiceId (Backend::metal) == 4);
static_assert (j37::render::backendChoiceId (Backend::directX11) == 5);
static_assert (j37::render::backendChoiceId (Backend::directX12) == 6);
static_assert (j37::render::backendChoiceId (Backend::sokol) == 7);
static_assert (j37::render::backendChoiceId (Backend::bgfx) == 8);
static_assert (j37::render::backendChoiceId (Backend::cpu) == 9);

static_assert (j37::render::backendFromChoiceId (1) == Backend::autoDetect);
static_assert (j37::render::backendFromChoiceId (2) == Backend::openGL);
static_assert (j37::render::backendFromChoiceId (3) == Backend::vulkan);
static_assert (j37::render::backendFromChoiceId (4) == Backend::metal);
static_assert (j37::render::backendFromChoiceId (5) == Backend::directX11);
static_assert (j37::render::backendFromChoiceId (6) == Backend::directX12);
static_assert (j37::render::backendFromChoiceId (7) == Backend::sokol);
static_assert (j37::render::backendFromChoiceId (8) == Backend::bgfx);
static_assert (j37::render::backendFromChoiceId (9) == Backend::cpu);
static_assert (j37::render::backendFromChoiceId (0) == Backend::autoDetect);
static_assert (j37::render::backendFromChoiceId (10) == Backend::autoDetect);
static_assert (j37::render::backendFromChoiceId (-1) == Backend::autoDetect);

namespace
{

bool checkAutoAndCpu()
{
    return j37::render::isBackendSelectable (Backend::autoDetect)
        && j37::render::isBackendSelectable (Backend::cpu)
        && j37::render::runningBackend (Backend::cpu) == Backend::cpu;
}

[[maybe_unused]] bool checkNativeBackend (Backend expected, bool checkAutoToo)
{
    if (j37::render::configuredBackend() != expected
        || j37::render::effectiveBackend() != expected
        || ! j37::render::isBackendSelectable (expected)
        || j37::render::runningBackend (expected) != expected)
        return false;

    return ! checkAutoToo
        || j37::render::runningBackend (Backend::autoDetect) == expected;
}

#if defined (J37_RENDER_BACKEND_SOKOL) && defined (J37_NATIVE_SOKOL)
constexpr auto expectedNative = Backend::sokol;
constexpr int nativeCheckCode = 2;
#elif defined (J37_RENDER_BACKEND_D3D11) && defined (J37_NATIVE_D3D11)
constexpr auto expectedNative = Backend::directX11;
constexpr int nativeCheckCode = 6;
#elif defined (J37_RENDER_BACKEND_D3D12) && defined (J37_NATIVE_D3D12)
constexpr auto expectedNative = Backend::directX12;
constexpr int nativeCheckCode = 7;
#elif defined (J37_RENDER_BACKEND_VULKAN) && defined (J37_NATIVE_VULKAN)
constexpr auto expectedNative = Backend::vulkan;
constexpr int nativeCheckCode = 8;
#elif defined (J37_RENDER_BACKEND_BGFX) && defined (J37_NATIVE_BGFX)
constexpr auto expectedNative = Backend::bgfx;
constexpr int nativeCheckCode = 9;
#elif defined (J37_RENDER_BACKEND_OPENGL)
constexpr auto expectedNative = Backend::openGL;
constexpr int nativeCheckCode = 3;
#else
constexpr auto expectedNative = Backend::openGL;
constexpr int nativeCheckCode = 4;
#endif

int checkConfiguredNative ()
{
#if defined (J37_RENDER_BACKEND_SOKOL) && defined (J37_NATIVE_SOKOL)
    return checkNativeBackend (Backend::sokol, true) ? 0 : nativeCheckCode;
#elif defined (J37_RENDER_BACKEND_D3D11) && defined (J37_NATIVE_D3D11)
    return checkNativeBackend (Backend::directX11, true) ? 0 : nativeCheckCode;
#elif defined (J37_RENDER_BACKEND_D3D12) && defined (J37_NATIVE_D3D12)
    return checkNativeBackend (Backend::directX12, true) ? 0 : nativeCheckCode;
#elif defined (J37_RENDER_BACKEND_VULKAN) && defined (J37_NATIVE_VULKAN)
    return checkNativeBackend (Backend::vulkan, true) ? 0 : nativeCheckCode;
#elif defined (J37_RENDER_BACKEND_BGFX) && defined (J37_NATIVE_BGFX)
    return checkNativeBackend (Backend::bgfx, true) ? 0 : nativeCheckCode;
#elif defined (J37_RENDER_BACKEND_OPENGL)
    return checkNativeBackend (Backend::openGL, false) ? 0 : nativeCheckCode;
#else
    return -1;
#endif
}

int checkConfigured ()
{
    if (const auto code = checkConfiguredNative (); code >= 0)
        return code;
    if (j37::render::configuredBackend() != Backend::autoDetect
        || j37::render::effectiveBackend() != Backend::openGL
        || ! j37::render::isBackendSelectable (Backend::openGL)
        || j37::render::runningBackend (Backend::autoDetect) != Backend::openGL)
        return nativeCheckCode;
    return 0;
}

bool checkAllBackends()
{
    for (const auto backend : j37::render::allBackends)
    {
        const auto expected = backend == Backend::autoDetect
                           || backend == Backend::cpu
                           || backend == expectedNative;

        if (j37::render::isBackendSelectable (backend) != expected
            || j37::render::backendFromChoiceId (
                   j37::render::backendChoiceId (backend)) != backend)
            return false;
    }

    return true;
}

} // namespace

int main()
{
    if (! checkAutoAndCpu())
        return 1;

    if (const auto code = checkConfigured(); code != 0)
        return code;

    return checkAllBackends() ? 0 : 5;
}
