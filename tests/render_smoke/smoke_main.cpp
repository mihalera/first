// Runtime smoke for the native scene adapters.
//
// It opens one hidden top-level window, puts a plain JUCE component in it so
// the component has a real native peer, and then asks each adapter that this
// build compiled in to do the whole job once: create the device, attach a
// child surface, draw one real scene frame a few times, resize once, and shut
// down. It prints one line per adapter and exits 0 only when every compiled-in
// adapter drew without a fatal failure; an adapter that is not compiled into
// this binary is reported as SKIP, never as a pass.
//
// The frame comes from the shipping TapeScene, so the geometry and the draws
// are the ones the editor hands to the adapters, not a triangle invented here.

// Apple headers FIRST. JuceHeader.h ends with `using namespace juce;`, and
// including any Carbon header (CoreFoundation pulls MacTypes.h) after that
// makes Carbon's `Point` typedef ambiguous with juce::Point<...> - the same
// trap NativeRenderer_Metal.mm avoids by putting Apple headers first.
// JUCE_MAC is not defined yet at this point, so gate on __APPLE__.
#if defined (__APPLE__)
 #include <CoreFoundation/CoreFoundation.h>
#endif

#include <JuceHeader.h>

#include "GUI/NativeRenderer.h"
#include "GUI/TapeScene.h"

#if JUCE_WINDOWS
 #define NOMINMAX 1
 #include <windows.h>
#endif

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace
{

struct SmokeWindow final : public juce::DocumentWindow
{
    SmokeWindow()
        : juce::DocumentWindow (
              "j37 render smoke",
              juce::Colours::black,
              juce::DocumentWindow::TitleBarButtons::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new juce::Component(), true);
        setBounds (0, 0, 240, 400);
        setVisible (true);
    }
};

struct SmokeResult
{
    const char* backendId = "";
    bool compiledIn = false;
    bool drew = false;
    bool fatalAfter = false;
    std::string status;
};

void pumpMessages (int milliseconds)
{
    const auto stop = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (milliseconds);
#if JUCE_WINDOWS
    // JUCE_MODAL_LOOPS_PERMITTED is off in this build and JUCE 9's
    // MessageManager has no dispatchPendingMessages(): drive the native
    // message queue directly, which is what makes a peer appear.
    for (;;)
    {
        MSG message {};
        while (PeekMessageW (&message, nullptr, 0, 0, PM_REMOVE) != 0)
        {
            if (message.message == WM_QUIT)
                return;
            TranslateMessage (&message);
            DispatchMessageW (&message);
        }
        if (juce::Time::getMillisecondCounter() >= stop)
            break;
        juce::Thread::sleep (2);
    }
#elif JUCE_MAC
    // JUCE_MODAL_LOOPS_PERMITTED is 0 in this build (JUCE's default), so
    // MessageManager::runDispatchLoopUntil() is not declared. Drive the
    // CFRunLoop the way JUCE's own (omitted) implementation does and let
    // JUCE's runloop source drain the queued messages and timers; the
    // Apple-event half of that implementation is not needed here because
    // no native event needs dispatching - peers appear from JUCE's own
    // message queue once it runs.
    const auto endTime = CFAbsoluteTimeGetCurrent()
                       + static_cast<double> (milliseconds) * 0.001;
    while (CFAbsoluteTimeGetCurrent() < endTime)
    {
        CFRunLoopRunInMode (kCFRunLoopDefaultMode,
                            juce::jmin (0.01, endTime - CFAbsoluteTimeGetCurrent()),
                            true);
        juce::Thread::sleep (1);
    }
#else
    (void) stop;
    juce::Thread::sleep (milliseconds);
#endif
}

std::string toStdString (const juce::String& value)
{
    return value.toStdString();
}

SmokeResult runOne (j37::render::Backend backend, const char* backendId, bool compiledIn,
                    juce::Component& peerOwner)
{
    SmokeResult result;
    result.backendId = backendId;
    result.compiledIn = compiledIn;

    if (! compiledIn)
    {
        result.status = "SKIP binary was built without this backend";
        return result;
    }

    auto renderer = j37::render::createNativeRenderer (backend);
    if (renderer == nullptr)
    {
        result.status = "FAIL createNativeRenderer returned null";
        return result;
    }

    j37::render::NativeRenderer::Config config;
    config.width = 240;
    config.height = 400;
    config.framesInFlight = 2;
    config.validation = true;
    config.positionX = 0;
    config.positionY = 0;
    config.vsyncInterval = 0;

    const auto initialised = renderer->initialise (peerOwner, config);
    result.status = toStdString (renderer->status());
    std::printf ("render-smoke %-10s initialise=%d initialised=%d presentable=%d status=%s\n",
                 result.backendId, initialised ? 1 : 0,
                 renderer->isInitialised () ? 1 : 0, renderer->isPresentable () ? 1 : 0,
                 result.status.c_str ());
    if (! initialised)
    {
        result.status = "FAIL initialise: " + result.status;
        renderer->shutdown();
        return result;
    }

    if (backend == j37::render::Backend::sokol)
        // Sokol's device appears on JUCE's GL thread after attach. Pump the
        // message queue until the first GL frame has run, or report the
        // refusal exactly instead of failing on the first beginFrame().
        for (auto waited = 0; waited < 2000 && ! renderer->isPresentable(); waited += 10)
            pumpMessages (10);

    TapeScene scene;
    if (peerOwner.getPeer() == nullptr)
    {
        result.status = "FAIL the smoke component gained no native peer";
        renderer->shutdown();
        return result;
    }

    auto drewAny = false;
    for (auto frameIndex = 0; frameIndex < 3; ++frameIndex)
    {
        auto frame = scene.advanceAndBuildFrame (240, 400);
        if (! j37::render::isValid (frame))
        {
            result.status = "FAIL the shipping scene produced an invalid frame";
            break;
        }
        if (! renderer->beginFrame())
        {
            if (backend == j37::render::Backend::sokol)
            {
                pumpMessages (200);
                if (! renderer->beginFrame())
                {
                    std::printf ("render-smoke %-10s beginFrame=false fatal=%d status=%s\n",
                                 result.backendId, renderer->hasFatalFailure () ? 1 : 0,
                                 toStdString (renderer->status ()).c_str ());
                    result.status = "FAIL beginFrame refused the frame";
                    break;
                }
            }
            else
            {
                std::printf ("render-smoke %-10s beginFrame=false fatal=%d status=%s\n",
                             result.backendId, renderer->hasFatalFailure () ? 1 : 0,
                             toStdString (renderer->status ()).c_str ());
                result.status = "FAIL beginFrame refused the frame";
                break;
            }
        }
        renderer->clear (juce::Colours::black);
        const auto drewThisFrame = renderer->drawScene (frame);
        std::printf ("render-smoke %-10s frame=%d drawScene=%d fatal=%d isInitialised=%d\n",
                     result.backendId, frameIndex, drewThisFrame ? 1 : 0,
                     renderer->hasFatalFailure () ? 1 : 0, renderer->isInitialised () ? 1 : 0);
        drewAny = drewAny || drewThisFrame;
        renderer->endFrame();
        if (backend == j37::render::Backend::sokol)
            // Sokol only submits the frame to JUCE's GL thread here. Pump
            // messages until that thread has presented it, so a failed
            // device setup is seen by this loop, not lost after the test.
            pumpMessages (200);
        result.fatalAfter = renderer->hasFatalFailure();
        if (! drewThisFrame)
        {
            // D3D12 keeps the exact refusal apart from its healthy status:
            // status() must stay a plain backend name until the device dies.
            std::printf ("render-smoke %-10s refusal=%s\n", result.backendId,
                         toStdString (renderer->status ()).c_str ());
            result.status = "FAIL drawScene returned false: " + toStdString (renderer->status ());
            break;
        }
    }

    if (drewAny && ! renderer->hasFatalFailure())
    {
        auto resizedFrame = scene.advanceAndBuildFrame (180, 320);
        config.width = 180;
        config.height = 320;
        renderer->resize (config);
        if (j37::render::isValid (resizedFrame) && renderer->beginFrame())
        {
            renderer->clear (juce::Colours::black);
            drewAny = renderer->drawScene (resizedFrame) && drewAny;
            renderer->endFrame();
            if (backend == j37::render::Backend::sokol)
                pumpMessages (200);
        }
        else
        {
            drewAny = false;
            result.status = "FAIL the resized frame did not draw";
        }
    }

    result.drew = drewAny && ! result.fatalAfter && ! renderer->hasFatalFailure();
    if (result.drew)
        result.status = "PASS drew " + toStdString (renderer->status());

    renderer->shutdown();
    return result;
}

bool isCompiledIn (j37::render::Backend backend)
{
    switch (backend)
    {
        case j37::render::Backend::directX11:
        #if defined (J37_NATIVE_D3D11)
            return true;
        #else
            return false;
        #endif
        case j37::render::Backend::directX12:
        #if defined (J37_NATIVE_D3D12)
            return true;
        #else
            return false;
        #endif
        case j37::render::Backend::vulkan:
        #if defined (J37_NATIVE_VULKAN)
            return true;
        #else
            return false;
        #endif
        case j37::render::Backend::bgfx:
        #if defined (J37_NATIVE_BGFX)
            return true;
        #else
            return false;
        #endif
        case j37::render::Backend::sokol:
        #if defined (J37_NATIVE_SOKOL)
            return true;
        #else
            return false;
        #endif
        case j37::render::Backend::metal:
        #if defined (J37_NATIVE_METAL)
            return true;
        #else
            return false;
        #endif
        default:
            return false;
    }
}

} // namespace

int main (int, char**)
{
    juce::ScopedJuceInitialiser_GUI libraryInitialiser;

    auto failures = 0;
    {
        SmokeWindow window;
        auto* peerOwner = window.getContentComponent();
        pumpMessages (100);

        struct BackendCase
        {
            j37::render::Backend backend;
            const char* id;
        };

        const BackendCase cases[] {
            { j37::render::Backend::directX11, "directx11" },
            { j37::render::Backend::directX12, "directx12" },
            { j37::render::Backend::vulkan, "vulkan" },
            { j37::render::Backend::bgfx, "bgfx" },
            { j37::render::Backend::sokol, "sokol" },
            { j37::render::Backend::metal, "metal" },
        };

        for (const auto& testCase : cases)
        {
            const auto result = runOne (testCase.backend, testCase.id,
                                         isCompiledIn (testCase.backend), *peerOwner);
            std::printf ("render-smoke %-10s %s\n", result.backendId, result.status.c_str());
            if (result.compiledIn && ! result.drew)
                ++failures;
            // Give deferred destruction a chance to run before the next adapter
            // claims the same child window area.
            pumpMessages (30);
        }
    }

    if (failures != 0)
    {
        std::printf ("render-smoke: %d compiled-in backend(s) failed\n", failures);
        return 1;
    }

    std::printf ("render-smoke: every compiled-in backend drew\n");
    return 0;
}
