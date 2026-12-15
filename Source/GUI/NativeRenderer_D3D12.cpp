#include "NativeRenderer_D3D12.h"

#include <vector>

#if defined (J37_NATIVE_D3D12) && JUCE_WINDOWS
 #include <windows.h>
 #include <d3d12.h>
 #include <d3dcompiler.h>
 #include "TapeSceneDirectXShaders.h"
 #include <dxgi1_6.h>
 #include <wrl/client.h>
 #include <cstdint>
 #include <cstring>
 #include <utility>
namespace j37::render
{
namespace
{
using Microsoft::WRL::ComPtr;

/**
    DirectX 12 adapter.

    DirectX 12 has no implicit state, so this adapter owns the whole of the
    per-frame contract explicitly:

      - one command LIST per frame slot, each with its own allocator;
      - a fence value per slot, so slot N is only reused once the GPU has
        finished the frame recorded into it (a fence alone is not enough - the
        allocator has to be reset on the CPU only after that, and the same is
        true of the back buffers, which resize needs to release);
      - an RTV descriptor heap with one descriptor per back buffer.

    A swapchain buffer is normally left in the PRESENT state after Present(), so
    every frame records an explicit transition to RENDER_TARGET and back. That
    is not boilerplate: without it the debug layer reports the barrier mismatch
    and the swapchain texture can be torn down while still in flight.

    The child HWND is the presentation surface. A plugin host owns the
    top-level window, so this renderer parents its own WS_CHILD window to the
    host's peer rather than presenting into the host's own window.
*/
class D3D12Renderer final : public NativeRenderer
{
public:
    bool initialise (juce::Component& component, Config config) override
    {
        shutdown();

        const auto* peer = component.getPeer();
        if (peer == nullptr)
            return fail ("DirectX 12: the editor has no native peer yet");

        width = juce::jmax (1, config.width);
        height = juce::jmax (1, config.height);
        position = { config.positionX, config.positionY };
        frameCount = juce::jlimit (2, 3, config.framesInFlight);
        vsyncInterval = juce::jlimit (0, 4, config.vsyncInterval);
        validation = config.validation;

        auto* parent = static_cast<HWND> (peer->getNativeHandle());
        if (parent == nullptr)
            return fail ("DirectX 12: the host peer exposes no HWND");

        // initialise is a sequence of stages, each of which shuts the whole
        // renderer down on failure (fail() records the reason first). Split
        // this way a stage can be read - and its failure path checked -
        // without the other ten in the way.
        if (! createDeviceQueueAndFence()
            || ! createSurfaceAndSwapchain (parent)
            || ! createAllocatorsAndLists())
        {
            shutdown();
            return false;
        }

        if (! createRenderTargets() || ! createDepthStencil() || ! createConstantBuffer()
            || ! ensurePipeline())
        {
            shutdown();
            return fail ("DirectX 12: back buffer or scene pipeline creation failed");
        }

        frameIndex = 0;
        initialised = true;
        failure.clear();
        return true;
    }

private:
    bool createDeviceQueueAndFence()
    {
        // D3D11 already honours Config::validation; D3D12 ignored it, so a
        // hang arrived with no layer message at all. Enabling the debug layer
        // has to happen before the device exists to catch creation errors.
        if (validation)
        {
            ComPtr<ID3D12Debug> debug;
            if (SUCCEEDED (D3D12GetDebugInterface (IID_PPV_ARGS (&debug))))
                debug->EnableDebugLayer();
        }

        if (FAILED (D3D12CreateDevice (nullptr, D3D_FEATURE_LEVEL_11_0,
                                       IID_PPV_ARGS (&device))))
            return fail ("DirectX 12: device creation failed");

        D3D12_COMMAND_QUEUE_DESC queueDesc {};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        if (FAILED (device->CreateCommandQueue (&queueDesc, IID_PPV_ARGS (&queue))))
        {
            return fail ("DirectX 12: command queue creation failed");
        }

        if (FAILED (device->CreateFence (fenceValue, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS (&fence))))
        {
            return fail ("DirectX 12: fence creation failed");
        }

        // SetEventOnCompletion needs EVENT_MODIFY_STATE on the handle: a
        // default-deny DACL from CreateEventExW with dwFlags 0 refuses it with
        // E_ACCESSDENIED, which is why every mesh upload died at the fence wait.
        SECURITY_ATTRIBUTES securityAttributes {};
        securityAttributes.nLength = sizeof (securityAttributes);
        securityAttributes.bInheritHandle = FALSE;
        fenceEvent = CreateEventExW (&securityAttributes, nullptr,
                                     CREATE_EVENT_MANUAL_RESET, EVENT_MODIFY_STATE | SYNCHRONIZE);
        if (fenceEvent == nullptr)
        {
            return fail ("DirectX 12: fence event creation failed");
        }

        return true;
    }

    bool createSurfaceAndSwapchain (HWND parent)
    {
        childWindow = CreateWindowExW (0, L"STATIC", L"first-d3d12-surface",
                                       WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                       position.x, position.y, width, height,
                                       parent, nullptr, GetModuleHandleW (nullptr), nullptr);
        if (childWindow == nullptr)
        {
            return fail ("DirectX 12: child window creation failed");
        }

        ComPtr<IDXGIFactory4> factory;
        if (FAILED (CreateDXGIFactory2 (0, IID_PPV_ARGS (&factory))))
        {
            return fail ("DirectX 12: DXGI factory creation failed");
        }

        DXGI_SWAP_CHAIN_DESC1 desc {};
        desc.Width = static_cast<UINT> (width);
        desc.Height = static_cast<UINT> (height);
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferCount = static_cast<UINT> (frameCount);
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.SampleDesc.Count = 1;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

        ComPtr<IDXGISwapChain1> created;
        if (FAILED (factory->CreateSwapChainForHwnd (queue.Get(), childWindow, &desc,
                                                     nullptr, nullptr, &created))
            || FAILED (created.As (&swapChain)))
        {
            return fail ("DirectX 12: swapchain creation failed");
        }

        factory->MakeWindowAssociation (childWindow, DXGI_MWA_NO_ALT_ENTER);

        D3D12_DESCRIPTOR_HEAP_DESC heapDesc {};
        heapDesc.NumDescriptors = static_cast<UINT> (frameCount);
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        if (FAILED (device->CreateDescriptorHeap (&heapDesc, IID_PPV_ARGS (&rtvHeap))))
        {
            return fail ("DirectX 12: RTV heap creation failed");
        }

        return true;
    }

    bool createAllocatorsAndLists()
    {
        allocators.resize (static_cast<std::size_t> (frameCount));
        commandLists.resize (static_cast<std::size_t> (frameCount));

        for (std::size_t i = 0; i < allocators.size(); ++i)
        {
            if (FAILED (device->CreateCommandAllocator (D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                        IID_PPV_ARGS (&allocators[i]))))
            {
                return fail ("DirectX 12: command allocator creation failed");
            }

            if (FAILED (device->CreateCommandList (0, D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                   allocators[i].Get(), nullptr,
                                                   IID_PPV_ARGS (&commandLists[i]))))
            {
                return fail ("DirectX 12: command list creation failed");
            }

            // A command list is created open; it must be closed before it can be
            // executed, and before its allocator can be reset.
            commandLists[i]->Close();
            frameFenceValues[i] = fenceValue;
        }

        return true;
    }

public:
    void resize (Config config) override
    {
        const auto newWidth = juce::jmax (1, config.width);
        const auto newHeight = juce::jmax (1, config.height);
        const auto newPosition = juce::Point<int> (config.positionX, config.positionY);

        if (! initialised)
            return;

        if (childWindow != nullptr)
            SetWindowPos (childWindow, nullptr, newPosition.x, newPosition.y,
                          newWidth, newHeight, SWP_NOZORDER | SWP_NOACTIVATE);

        if (newWidth == width && newHeight == height)
        {
            position = newPosition;
            return;
        }

        // Resizing a swapchain while frames are in flight is undefined, so the
        // GPU is brought to a known state first and every back buffer is
        // released before ResizeBuffers is allowed to drop its own references.
        if (! waitForGpuIdle())
            return;

        width = newWidth;
        height = newHeight;
        position = newPosition;

        for (auto& buffer : backBuffers)
            buffer.Reset();

        if (FAILED (swapChain->ResizeBuffers (static_cast<UINT> (frameCount),
                                              static_cast<UINT> (width), static_cast<UINT> (height),
                                              DXGI_FORMAT_R8G8B8A8_UNORM, 0)))
        {
            shutdown();
            failure = "DirectX 12: swapchain resize failed";
            return;
        }

        if (! createRenderTargets() || ! createDepthStencil())
        {
            shutdown();
            failure = "DirectX 12: back buffer recreation failed";
        }
    }

    bool isPresentable() const noexcept override
    {
        return initialised && swapChain != nullptr && childWindow != nullptr
            && backBuffers[0] != nullptr && rtvHeap != nullptr;
    }

    void shutdown() noexcept override
    {
        // shutdown() is also used by initialise() before any device exists. In that
        // case there is nothing in flight and the empty state is already shut down.
        if (queue != nullptr && fence != nullptr && fenceEvent != nullptr
            && ! waitForGpuIdle())
        {
            // A timed-out but still-live device may be using resources. Preserve
            // those objects, but ensure a later destructor cannot retry shutdown
            // against a dead host HWND.
            if (device == nullptr || device->GetDeviceRemovedReason() == S_OK)
                return;
            initialised = false;
            return;
        }

        activeSlot = commandLists.size();
        for (auto& buffer : backBuffers)
            buffer.Reset();

        gpuMeshes.clear();
        uploadedFrom = nullptr;
        pipelineState.Reset();
        rootSignature.Reset();
        constantBuffer.Reset();
        depthStencil.Reset();
        dsvHeap.Reset();
        rtvHeap.Reset();
        swapChain.Reset();
        commandLists.clear();
        allocators.clear();
        fence.Reset();
        queue.Reset();
        device.Reset();

        if (fenceEvent != nullptr)
        {
            CloseHandle (fenceEvent);
            fenceEvent = nullptr;
        }

        if (childWindow != nullptr)
        {
            DestroyWindow (childWindow);
            childWindow = nullptr;
        }

        initialised = false;
    }

    bool beginFrame() override
    {
        if (! isPresentable())
            return false;

        const auto slot = frameIndex;

        // Wait for this slot's previous frame to retire before touching its
        // allocator or its back buffer. The wait is bounded: a fence that does
        // not signal means the GPU is gone or wedged, and blocking the editor's
        // message thread forever would take the whole host down with it. A
        // dropped frame is the correct answer here, not a shutdown.
                if (fence->GetCompletedValue() < frameFenceValues[slot])
        {
            // Manual-reset events stay signalled: reset before registering
            // this wait, or a later wait returns on an older fence value.
            ResetEvent (fenceEvent);
            if (FAILED (fence->SetEventOnCompletion (frameFenceValues[slot], fenceEvent)))
            {
                shutdown();
                return false;
            }

            if (WaitForSingleObject (fenceEvent, kFrameWaitMs) != WAIT_OBJECT_0)
                return false;
        }

        allocators[slot]->Reset();
        if (FAILED (commandLists[slot]->Reset (allocators[slot].Get(), nullptr)))
        {
            shutdown();
            return false;
        }

        activeSlot = slot;
        activeBackBuffer = swapChain->GetCurrentBackBufferIndex();
        return true;
    }

    bool drawScene (const SceneFrame& frame) override
    {
        // Smoke diagnostic: name the exact gate that refused the frame instead
        // of one silent false for four different failures.
        const auto refuse = [this] (const char* reason) {
            lastDrawRefusal = juce::String ("DirectX 12 drawScene refused: ") + reason
                              + " (pipelineReady=" + juce::String (pipelineReady ? 1 : 0)
                              + ", meshes=" + juce::String (static_cast<int> (gpuMeshes.size ()))
                              + ", activeSlot=" + juce::String (static_cast<int> (activeSlot)) + ")";
            failure = lastDrawRefusal;
            return false;
        };
        if (activeSlot >= commandLists.size () || ! pipelineReady)
            return refuse (activeSlot >= commandLists.size () ? "no active frame slot" : "pipeline is not ready");
        if (! ensureMeshesBool (frame))
        {
            // Keep the upload stage and HRESULT next to the frame refusal:
            // a dropped frame must still name why its meshes never arrived.
            return refuse ((juce::String ("mesh upload failed: ") + lastDrawRefusal).toRawUTF8 ());
        }

        auto* list = commandLists[activeSlot].Get();
        if (list == nullptr)
            return refuse ("the active command list is null");

        auto rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += static_cast<SIZE_T> (activeBackBuffer) * descriptorIncrement();
        D3D12_CPU_DESCRIPTOR_HANDLE dsv {};
        if (depthStencilViewValid)
            dsv = dsvHeap->GetCPUDescriptorHandleForHeapStart();
        list->OMSetRenderTargets (1, &rtv, FALSE, depthStencilViewValid ? &dsv : nullptr);

        list->SetGraphicsRootSignature (rootSignature.Get());
        list->SetPipelineState (pipelineState.Get());

        D3D12_VIEWPORT viewport {};
        viewport.Width = static_cast<FLOAT> (width);
        viewport.Height = static_cast<FLOAT> (height);
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        list->RSSetViewports (1, &viewport);
        D3D12_RECT scissor {};
        scissor.right = width;
        scissor.bottom = height;
        list->RSSetScissorRects (1, &scissor);
        list->IASetPrimitiveTopology (D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        void* mapped = nullptr;
        if (FAILED (constantBuffer->Map (0, nullptr, &mapped)))
            return refuse ("the constant buffer would not map");

        bool drewAny = false;
        for (const auto& draw : frame.draws)
        {
            if (draw.meshIndex >= gpuMeshes.size())
                continue;

            const auto uniforms = packBlock (frame, draw);
            std::memcpy (mapped, &uniforms, sizeof (uniforms));
            list->SetGraphicsRootConstantBufferView (0, constantBuffer->GetGPUVirtualAddress());

            const auto& mesh = gpuMeshes[draw.meshIndex];
            list->IASetVertexBuffers (0, 1, &mesh.vertexBufferView);
            list->IASetIndexBuffer (&mesh.indexBufferView);
            list->DrawIndexedInstanced (mesh.indexCount, 1, 0, 0, 0);
            drewAny = true;
        }
        constantBuffer->Unmap (0, nullptr);
        if (! drewAny)
            return refuse ("no draw had a usable mesh");
        return drewAny;
    }

    void clear (juce::Colour colour) override
    {
        clearColour = colour;

        if (! isPresentable() || activeSlot >= commandLists.size())
            return;

        auto* list = commandLists[activeSlot].Get();

        D3D12_RESOURCE_BARRIER toTarget {};
        toTarget.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toTarget.Transition.pResource = backBuffers[activeBackBuffer].Get();
        toTarget.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        toTarget.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        toTarget.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        list->ResourceBarrier (1, &toTarget);

        auto handle = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        handle.ptr += static_cast<SIZE_T> (activeBackBuffer) * descriptorIncrement();

        const FLOAT values[4] = { colour.getFloatRed(), colour.getFloatGreen(),
                              colour.getFloatBlue(), colour.getFloatAlpha() };
        list->OMSetRenderTargets (1, &handle, FALSE, nullptr);
        list->ClearRenderTargetView (handle, values, 0, nullptr);

        if (depthStencilViewValid && depthStencil != nullptr)
        {
            const auto dsv = dsvHeap->GetCPUDescriptorHandleForHeapStart ();
            list->ClearDepthStencilView (dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        }

        // The RT transition is undone in endFrame(), after the draw.

        // Depth is cleared here, in the same list that draws: OMSetRenderTargets
        // in drawScene() binds the DSV, and a clear recorded into a closed list
        // by another routine never reaches the GPU.
    }

    void endFrame() override
    {
        if (activeSlot >= commandLists.size())
            return;

        // If device loss invalidated presentation after beginFrame(), still close
        // and retire the open command list before leaving the frame slot reusable.
        if (! isPresentable())
        {
            auto* abandonedList = commandLists[activeSlot].Get();
            if (abandonedList != nullptr)
                abandonedList->Close();
            activeSlot = commandLists.size();
            return;
        }

        auto* list = commandLists[activeSlot].Get();

        D3D12_RESOURCE_BARRIER toPresent {};
        toPresent.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toPresent.Transition.pResource = backBuffers[activeBackBuffer].Get();
        toPresent.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        toPresent.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        toPresent.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        list->ResourceBarrier (1, &toPresent);

        if (FAILED (list->Close()))
        {
            shutdown();
            return;
        }

        ID3D12CommandList* lists[] { list };
        queue->ExecuteCommandLists (1, lists);

        const auto presentResult = swapChain->Present (static_cast<UINT> (vsyncInterval), 0);

        const auto submittedSlot = activeSlot;
        frameFenceValues[submittedSlot] = ++fenceValue;
        if (FAILED (queue->Signal (fence.Get(), frameFenceValues[submittedSlot])))
        {
            activeSlot = commandLists.size();
            shutdown();
            failure = "DirectX 12: failed to signal frame fence";
            return;
        }

        frameIndex = (submittedSlot + 1) % commandLists.size();
        activeSlot = commandLists.size();

        // DXGI_STATUS_OCCLUDED is the host minimising the editor, not a fault.
        if (FAILED (presentResult) && presentResult != DXGI_STATUS_OCCLUDED)
        {
            const auto removedReason = device != nullptr ? device->GetDeviceRemovedReason() : S_OK;
            failure = "DirectX 12: device removed (Present HRESULT "
                    + juce::String::toHexString (static_cast<int> (presentResult))
                    + ", device reason "
                    + juce::String::toHexString (static_cast<int> (removedReason)) + ")";
            shutdown();
        }
    }

    bool isInitialised() const noexcept override { return initialised; }

    juce::String status() const override
    {
        if (! initialised)
            return failure;

        if (lastDrawRefusal.isNotEmpty ())
            return lastDrawRefusal;

        return "DirectX 12 with " + juce::String (frameCount) + " frames in flight";
    }

private:
    /** How long a frame may wait for its slot's fence before the frame is
        dropped. Well above the worst case for a 3-buffer swapchain, and well
        below anything a user would call a hang. */
    static constexpr auto kFrameWaitMs = 500;

    bool fail (juce::String reason)
    {
        failure = std::move (reason);
        return false;
    }

    SIZE_T descriptorIncrement() const
    {
        return device != nullptr
            ? device->GetDescriptorHandleIncrementSize (D3D12_DESCRIPTOR_HEAP_TYPE_RTV)
            : 0;
    }

    directx::SceneUniforms packBlock (const SceneFrame& frame, const SceneDraw& draw) const noexcept
    {
        float packedParams[3] {};
        switch (draw.material)
        {
            case SceneMaterial::tapePack:
                packedParams[0] = draw.parameters[0];
                packedParams[1] = draw.parameters[1];
                break;
            case SceneMaterial::ribbon:
                packedParams[0] = draw.parameters[0];
                break;
            case SceneMaterial::controlPanel:
                packedParams[0] = draw.parameters[0];
                packedParams[1] = draw.parameters[1];
                packedParams[2] = draw.parameters[2];
                break;
            case SceneMaterial::knob:
                packedParams[0] = draw.parameters[0];
                break;
            case SceneMaterial::key:
                packedParams[1] = draw.parameters[1];
                break;
            case SceneMaterial::glow:
                packedParams[0] = draw.parameters[0];
                break;
            case SceneMaterial::solid:
                break;
        }
        const float globals[3] { frame.timeSeconds, frame.drive, frame.glow };
        return directx::packSceneUniforms (frame.viewProjection.data(), draw.model.data(),
                                           draw.normalMatrix.data(), draw.baseColour.data(),
                                           draw.highlightColour.data(), packedParams,
                                           static_cast<float> (draw.material),
                                           frame.textureWeights.data(), globals,
                                           frame.lightDirection.data());
    }

    bool createDepthStencil()
    {
        if (device == nullptr)
            return false;

        if (dsvHeap == nullptr)
        {
            D3D12_DESCRIPTOR_HEAP_DESC heapDesc {};
            heapDesc.NumDescriptors = 1;
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
            if (FAILED (device->CreateDescriptorHeap (&heapDesc, IID_PPV_ARGS (&dsvHeap))))
                return false;
        }

        D3D12_HEAP_PROPERTIES heapProps {};
        heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

        D3D12_RESOURCE_DESC desc {};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = static_cast<UINT64> (width);
        desc.Height = static_cast<UINT> (height);
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_D32_FLOAT;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

        D3D12_CLEAR_VALUE clearValue {};
        clearValue.Format = DXGI_FORMAT_D32_FLOAT;
        clearValue.DepthStencil.Depth = 1.0f;

        depthStencil.Reset();
        if (FAILED (device->CreateCommittedResource (&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
                                                     D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearValue,
                                                     IID_PPV_ARGS (&depthStencil))))
            return false;

        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc {};
        dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
        dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        device->CreateDepthStencilView (depthStencil.Get(), &dsvDesc,
                                        dsvHeap->GetCPUDescriptorHandleForHeapStart());
        depthStencilViewValid = true;
        return true;
    }

    bool createConstantBuffer()
    {
        D3D12_HEAP_PROPERTIES heapProps {};
        heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

        D3D12_RESOURCE_DESC desc {};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = (sizeof (directx::SceneUniforms) + 255) & ~static_cast<UINT64> (255);
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        constantBuffer.Reset();
        return SUCCEEDED (device->CreateCommittedResource (&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
                                                           D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                           IID_PPV_ARGS (&constantBuffer)));
    }

    bool ensurePipeline()
    {
        if (pipelineReady)
            return true;
        if (device == nullptr)
            return false;

        ComPtr<ID3DBlob> vertexBlob;
        ComPtr<ID3DBlob> pixelBlob;
        ComPtr<ID3DBlob> errors;
        if (FAILED (D3DCompile (directx::vertexShader, sizeof (directx::vertexShader) - 1,
                                nullptr, nullptr, nullptr, "tapeSceneVertex", "vs_5_0",
                                D3DCOMPILE_ENABLE_STRICTNESS, 0, &vertexBlob, &errors))
            || FAILED (D3DCompile (directx::fragmentShader, sizeof (directx::fragmentShader) - 1,
                                   nullptr, nullptr, nullptr, "tapeSceneFragment", "ps_5_0",
                                   D3DCOMPILE_ENABLE_STRICTNESS, 0, &pixelBlob, &errors)))
            return false;

        D3D12_ROOT_PARAMETER rootParam {};
        rootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParam.Descriptor.ShaderRegister = 0;
        rootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        D3D12_ROOT_SIGNATURE_DESC rootDesc {};
        rootDesc.NumParameters = 1;
        rootDesc.pParameters = &rootParam;
        rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        ComPtr<ID3DBlob> rootBlob;
        ComPtr<ID3DBlob> rootErrors;
        if (FAILED (D3D12SerializeRootSignature (&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1,
                                                 &rootBlob, &rootErrors))
            || FAILED (device->CreateRootSignature (0, rootBlob->GetBufferPointer(),
                                                    rootBlob->GetBufferSize(),
                                                    IID_PPV_ARGS (&rootSignature))))
        {
            failure = "DirectX 12 drawScene refused: root signature creation failed";
            return false;
        }

        const D3D12_INPUT_ELEMENT_DESC elements[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso {};
        pso.pRootSignature = rootSignature.Get();
        pso.VS = { vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize() };
        pso.PS = { pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize() };
        pso.InputLayout = { elements, 2 };
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.SampleMask = UINT_MAX;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        pso.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        pso.SampleDesc.Count = 1;
        auto& raster = pso.RasterizerState;
        raster.FillMode = D3D12_FILL_MODE_SOLID;
        raster.CullMode = D3D12_CULL_MODE_NONE;
        auto& blend = pso.BlendState.RenderTarget[0];
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        auto& depth = pso.DepthStencilState;
        depth.DepthEnable = TRUE;
        depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        depth.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

        if (FAILED (device->CreateGraphicsPipelineState (&pso, IID_PPV_ARGS (&pipelineState))))
        {
            failure = "DirectX 12 drawScene refused: graphics pipeline creation failed";
            return false;
        }

        pipelineReady = true;
        return true;
    }

    bool ensureMeshesBool (const SceneFrame& frame)
    {
        auto& meshes = ensureMeshes (frame);
        return meshes.size() == (frame.meshes != nullptr ? frame.meshes->size() : 0)
            || ! meshes.empty();
    }

    bool createRenderTargets()
    {
        if (swapChain == nullptr || device == nullptr || rtvHeap == nullptr)
            return false;

        auto handle = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        const auto increment = descriptorIncrement();

        for (int i = 0; i < frameCount; ++i)
        {
            if (FAILED (swapChain->GetBuffer (static_cast<UINT> (i), IID_PPV_ARGS (&backBuffers[i]))))
                return false;

            device->CreateRenderTargetView (backBuffers[i].Get(), nullptr, handle);
            handle.ptr += increment;
        }

        return true;
    }

    bool waitForGpuIdle() noexcept
    {
        if (queue == nullptr || fence == nullptr || fenceEvent == nullptr)
            return true;

        const auto target = ++fenceValue;
        const auto signalResult = queue->Signal (fence.Get(), target);
        if (signalResult != S_OK)
        {
            failure = "DirectX 12: failed to signal GPU-idle fence";
            return false;
        }

        // Manual-reset events stay signalled. Reset before registering the new
        // fence target so an earlier wait cannot make this wait return early.
        ResetEvent (fenceEvent);
        const auto eventResult = fence->SetEventOnCompletion (target, fenceEvent);
        const auto waitResult = eventResult == S_OK
            ? WaitForSingleObject (fenceEvent, 2000) : WAIT_FAILED;

        if (signalResult == S_OK && eventResult == S_OK && waitResult == WAIT_OBJECT_0)
            return true;

        // Preserve all GPU-owned resources until a later successful wait; a
        // timeout is not evidence that the queue has stopped using them.
        failure = waitResult == WAIT_TIMEOUT
            ? "DirectX 12: timed out waiting for GPU idle"
            : "DirectX 12: failed waiting for GPU idle";
        return false;
    }

    ComPtr<ID3D12Device> device;
    bool validation = false;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;
    ComPtr<IDXGISwapChain3> swapChain;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    ComPtr<ID3D12DescriptorHeap> dsvHeap;
    ComPtr<ID3D12Resource> depthStencil;
    bool depthStencilViewValid = false;
    bool pipelineReady = false;
    std::vector<ComPtr<ID3D12CommandAllocator>> allocators;
    std::vector<ComPtr<ID3D12GraphicsCommandList>> commandLists;
    ComPtr<ID3D12Resource> backBuffers[3];
    UINT64 frameFenceValues[3] {};
    HANDLE fenceEvent = nullptr;
    UINT64 fenceValue = 0;
    HWND childWindow = nullptr;
    std::size_t frameIndex = 0;
    std::size_t activeSlot = 3;   ///< past the end means "no frame in flight"
    unsigned activeBackBuffer = 0;
    juce::Point<int> position;
    juce::Colour clearColour;
    juce::String failure;
    // The last stage that refused a frame. Kept apart from `failure` because
    // status() must still report a working renderer after a dropped frame,
    // while a caller that saw drawScene() return false needs the exact gate.
    juce::String lastDrawRefusal;
    int width = 1;
    int height = 1;
    int frameCount = 2;
    int vsyncInterval = 1;
    bool initialised = false;

    // Draw-scene resources
    ComPtr<ID3D12RootSignature> rootSignature;
    ComPtr<ID3D12PipelineState> pipelineState;
    // D3D12 has no input-layout object: the layout lives in the pipeline state's input layout, so there is no member to own here. The old ID3D12InputLayout declaration named a type the API does not have.
    struct Mesh
    {
        ComPtr<ID3D12Resource> vertexBuffer;
        D3D12_VERTEX_BUFFER_VIEW vertexBufferView;
        ComPtr<ID3D12Resource> indexBuffer;
        D3D12_INDEX_BUFFER_VIEW indexBufferView;
        UINT indexCount = 0;
        UINT vertexStride = 0;
        UINT startSlot = 0;
        UINT baseVertexIndex = 0;
    };
    ComPtr<ID3D12Resource> constantBuffer;
    // Uploads the frame's shared meshes once, the shape the Sokol backend
    // and the fixed D3D11 backend use: frame.meshes is immutable and shared,
    // so the upload is keyed on its address and skipped while gpuMeshes holds
    // that topology. Each buffer is a committed default-heap resource fed by
    // an upload-heap copy through the command list and a fence wait, done
    // here on the message thread outside the frame path: the first frame
    // that uploads pays it, later frames reuse the buffers.
    //
    // CD3DX12 helpers are spelled out by hand: the SDK headers this file
    // includes carry no d3dx12.h, and a helper that needs its own include
    // to exist is one more thing no build was checking.
    std::vector<Mesh>& ensureMeshes (const SceneFrame& frame)
    {
        if (uploadedFrom == frame.meshes.get() && ! gpuMeshes.empty())
            return gpuMeshes;

        gpuMeshes.clear();
        uploadedFrom = frame.meshes.get();

        if (! frame.meshes || device == nullptr || queue == nullptr)
            return gpuMeshes;

        gpuMeshes.reserve (frame.meshes->size());

        for (const auto& geometry : *frame.meshes)
        {
            if (geometry.indices.empty() || geometry.vertices.empty())
                continue;

            Mesh mesh;
            mesh.vertexStride = static_cast<UINT> (sizeof (SceneVertex));
            mesh.baseVertexIndex = 0;
            mesh.indexCount = static_cast<UINT> (geometry.indices.size());

            const bool verticesOk = makeGpuBuffer (geometry.vertices.data(),
                                                geometry.vertices.size() * sizeof (SceneVertex),
                                                false, mesh.vertexBuffer, mesh.vertexBufferView,
                                                mesh.indexBufferView, mesh.vertexStride);
            const bool indicesOk = verticesOk
                && makeGpuBuffer (geometry.indices.data(),
                             geometry.indices.size() * sizeof (std::uint32_t),
                             true, mesh.indexBuffer, mesh.vertexBufferView,
                             mesh.indexBufferView, mesh.vertexStride);

            if (! indicesOk)
            {
                gpuMeshes.clear();
                uploadedFrom = nullptr;
                return gpuMeshes;
            }

            gpuMeshes.push_back (std::move (mesh));
        }

        return gpuMeshes;
    }

    bool uploadBufferContents (ID3D12Resource* resource, ID3D12Resource* upload,
                               const void* data, std::size_t bytes, bool isIndex)
    {
        const auto describeFailure = [this] (const char* stage, HRESULT hr) {
            lastDrawRefusal = juce::String ("DirectX 12 mesh upload failed at ") + stage
                              + " (HRESULT " + juce::String::toHexString (static_cast<int> (hr)) + ")";
            failure = lastDrawRefusal;
            return false;
        };

        void* mapped = nullptr;
        if (const auto mapResult = upload->Map (0, nullptr, &mapped); FAILED (mapResult))
            return describeFailure ("Map", mapResult);
        std::memcpy (mapped, data, bytes);
        upload->Unmap (0, nullptr);

        // A dedicated allocator/list pair, never a frame slot: an upload made
        // while a frame is open must not touch the list that frame records
        // into (the old code Reset()ed commandLists.front(), which is the
        // active frame's list whenever slot 0 is in flight).
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12GraphicsCommandList> list;
        if (const auto createResult = device->CreateCommandAllocator (D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                                      IID_PPV_ARGS (&allocator)); FAILED (createResult))
            return describeFailure ("CreateCommandAllocator", createResult);
        const auto createResult = device->CreateCommandList (0, D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                              allocator.Get (), nullptr,
                                                              IID_PPV_ARGS (&list));
        if (FAILED (createResult))
            return describeFailure ("CreateCommandList", createResult);

        list->CopyResource (resource, upload);
        // The destination was created in COMMON, which for a buffer is the
        // same state the input assembler reads it in, so no transition is
        // recorded: a COMMON -> VERTEX_AND_CONSTANT_BUFFER barrier on a
        // resource the runtime still tracks as COMMON is a state error, and
        // on this driver it removes the device instead of naming one.
        if (const auto closeResult = list->Close (); FAILED (closeResult))
            return describeFailure ("Close", closeResult);

        ID3D12CommandList* lists[] = { list.Get () };
        queue->ExecuteCommandLists (1, lists);

        const auto signalValue = ++fenceValue;
        if (const auto signalResult = queue->Signal (fence.Get (), signalValue); FAILED (signalResult))
            return describeFailure ("Signal", signalResult);
        if (fence->GetCompletedValue () < signalValue)
        {
            if (fenceEvent == nullptr)
                fenceEvent = CreateEventW (nullptr, FALSE, FALSE, nullptr);
            if (fenceEvent == nullptr)
                return describeFailure ("CreateEventW", E_FAIL);
            ResetEvent (fenceEvent);
            if (const auto eventResult = fence->SetEventOnCompletion (signalValue, fenceEvent); FAILED (eventResult))
                return describeFailure ("SetEventOnCompletion", eventResult);
            if (WaitForSingleObject (fenceEvent, INFINITE) != WAIT_OBJECT_0)
                return describeFailure ("WaitForSingleObject", E_FAIL);
        }

        return true;
    }

    bool makeGpuBuffer (const void* data, std::size_t bytes, bool isIndex,
                        ComPtr<ID3D12Resource>& resource,
                        D3D12_VERTEX_BUFFER_VIEW& vertexView,
                        D3D12_INDEX_BUFFER_VIEW& indexView,
                        UINT vertexStride)
    {
        D3D12_HEAP_PROPERTIES heapProps {};
        heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

        D3D12_RESOURCE_DESC desc {};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = static_cast<UINT64> (bytes);
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_UNKNOWN;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        if (FAILED (device->CreateCommittedResource (
                &heapProps, D3D12_HEAP_FLAG_NONE, &desc,
                D3D12_RESOURCE_STATE_COMMON, nullptr,
                IID_PPV_ARGS (&resource))))
            return false;

        D3D12_HEAP_PROPERTIES uploadProps {};
        uploadProps.Type = D3D12_HEAP_TYPE_UPLOAD;
        ComPtr<ID3D12Resource> upload;
        if (FAILED (device->CreateCommittedResource (
                &uploadProps, D3D12_HEAP_FLAG_NONE, &desc,
                D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                IID_PPV_ARGS (&upload))))
            return false;

        if (! uploadBufferContents (resource.Get (), upload.Get (), data, bytes, isIndex))
            return false;

        const auto gpuAddress = resource->GetGPUVirtualAddress ();
        if (isIndex)
        {
            indexView.BufferLocation = gpuAddress;
            indexView.SizeInBytes = static_cast<UINT> (bytes);
            indexView.Format = DXGI_FORMAT_R32_UINT;
        }
        else
        {
            vertexView.BufferLocation = gpuAddress;
            vertexView.SizeInBytes = static_cast<UINT> (bytes);
            vertexView.StrideInBytes = vertexStride;
        }
        return true;
    }


    std::vector<Mesh> gpuMeshes;
    const std::vector<SceneMesh>* uploadedFrom = nullptr;
    SIZE_T descriptorIncrementCached = 0;
};
}

std::unique_ptr<NativeRenderer> createD3D12Renderer()
{
    return std::make_unique<D3D12Renderer>();
}
}
#else
namespace j37::render
{
std::unique_ptr<NativeRenderer> createD3D12Renderer() { return {}; }
}
#endif