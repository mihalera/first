#include "NativeRenderer_D3D11.h"

#if defined (J37_NATIVE_D3D11) && JUCE_WINDOWS
 #include <windows.h>
 #include <d3d11.h>
 #include <d3dcompiler.h>
 #include "TapeSceneDirectXShaders.h"
 #include <dxgi.h>
 #include <dxgi1_2.h>
 #include <wrl/client.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace j37::render
{
namespace
{
using Microsoft::WRL::ComPtr;

/**
    DirectX 11 adapter.

    The device, the swapchain and the render target view are message-thread
    objects created once and kept. The child HWND is what makes the transport
    visible: a plugin host owns the top-level window, so this renderer parents
    its own WS_CHILD window to the host's peer and presents into that.

    Resize is ordered against the GPU. ResizeBuffers fails while a buffer is
    still referenced by an in-flight Present, so the target is detached from the
    context first and the view is dropped before the swapchain is resized.
*/
class D3D11Renderer final : public NativeRenderer
{
public:
    bool initialise (juce::Component& component, Config config) override
    {
        shutdown();

        const auto* peer = component.getPeer();
        if (peer == nullptr)
            return fail ("DirectX 11: the editor has no native peer yet");

        width = juce::jmax (1, config.width);
        height = juce::jmax (1, config.height);
        position = { config.positionX, config.positionY };
        vsyncInterval = juce::jlimit (0, 4, config.vsyncInterval);

        auto* parent = static_cast<HWND> (peer->getNativeHandle());
        if (parent == nullptr)
            return fail ("DirectX 11: the host peer exposes no HWND");

        // The device is created on the default adapter, so the scene shares the
        // host's GPU and needs no adapter enumeration or fallback ordering.
        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
        auto createFlags = config.validation ? D3D11_CREATE_DEVICE_DEBUG : 0u;
        auto createResult = D3D11CreateDevice (nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                               createFlags, levels, 2, D3D11_SDK_VERSION,
                                               &device, &featureLevel, &context);
        // Debug runtimes are optional. A validation-enabled build should still
        // run on machines without the Graphics Tools feature installed.
        if (FAILED (createResult) && config.validation)
        {
            createFlags = 0;
            createResult = D3D11CreateDevice (nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                              createFlags, levels, 2, D3D11_SDK_VERSION,
                                              &device, &featureLevel, &context);
        }
        if (FAILED (createResult))
            return fail ("DirectX 11: device creation failed");

        childWindow = CreateWindowExW (0, L"STATIC", L"first-d3d11-surface",
                                       WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                       position.x, position.y, width, height,
                                       parent, nullptr, GetModuleHandleW (nullptr), nullptr);
        if (childWindow == nullptr)
        {
            const auto reason = juce::String ("DirectX 11: child window creation failed (")
                                    + juce::String::toHexString ((int) GetLastError()) + ")";
            shutdown();
            return fail (reason);
        }

        DXGI_SWAP_CHAIN_DESC1 desc {};
        desc.Width = static_cast<UINT> (width);
        desc.Height = static_cast<UINT> (height);
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        ComPtr<IDXGIFactory2> factory;
        ComPtr<IDXGIDevice> dxgiDevice;
        ComPtr<IDXGIAdapter> adapter;
        if (FAILED (device.As (&dxgiDevice))
            || FAILED (dxgiDevice->GetAdapter (&adapter))
            || FAILED (adapter->GetParent (IID_PPV_ARGS (&factory)))
            || FAILED (factory->CreateSwapChainForHwnd (device.Get(), childWindow, &desc,
                                                        nullptr, nullptr, &swapChain))
            || FAILED (factory->MakeWindowAssociation (childWindow, DXGI_MWA_NO_ALT_ENTER)))
        {
            shutdown();
            return fail ("DirectX 11: swapchain creation failed");
        }

        if (! createRenderTarget() || ! createScenePipeline())
        {
            shutdown();
            return fail ("DirectX 11: render target or scene pipeline creation failed");
        }

        initialised = true;
        failure.clear();
        return true;
    }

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

        width = newWidth;
        height = newHeight;
        position = newPosition;

        // A buffer still referenced by the GPU cannot be resized, so the target
        // is detached from the context and dropped before ResizeBuffers.
        context->OMSetRenderTargets (0, nullptr, nullptr);
        renderTarget.Reset();
        depthStencilView.Reset();
        depthStencilTexture.Reset();

        if (swapChain != nullptr)
        {
            if (FAILED (swapChain->ResizeBuffers (0, static_cast<UINT> (width),
                                                   static_cast<UINT> (height),
                                                   DXGI_FORMAT_UNKNOWN, 0)))
            {
                failure = "DirectX 11: swapchain resize failed";
                shutdown();
                return;
            }

            if (! createRenderTarget())
            {
                failure = "DirectX 11: render target recreation failed";
                shutdown();
            }
        }
    }

    bool isPresentable() const noexcept override
    {
        return initialised && swapChain != nullptr && childWindow != nullptr
            && renderTarget != nullptr;
    }

    void shutdown() noexcept override
    {
        // Unbind before releasing: a view pointing at a destroyed back buffer is
        // the classic D3D11 shutdown crash.
        if (context != nullptr)
        {
            context->OMSetRenderTargets (0, nullptr, nullptr);
            context->Flush();
        }

        if (context != nullptr)
        {
            context->VSSetShader (nullptr, nullptr, 0);
            context->PSSetShader (nullptr, nullptr, 0);
            context->RSSetState (nullptr);
            context->OMSetDepthStencilState (nullptr, 0);
        }
        vertexShader.Reset();
        pixelShader.Reset();
        inputLayout.Reset();
        constantBuffer.Reset();
        rasterizerState.Reset();
        depthState.Reset();
        depthStencilView.Reset();
        depthStencilTexture.Reset();
        gpuMeshes.clear();
        uploadedFrom = nullptr;
        pipelineReady = false;
        renderTarget.Reset();
        swapChain.Reset();
        context.Reset();
        device.Reset();

        if (childWindow != nullptr)
        {
            DestroyWindow (childWindow);
            childWindow = nullptr;
        }

        initialised = false;
    }

    bool beginFrame() override
    {
        return isPresentable() && renderTarget != nullptr;
    }

    bool drawScene (const SceneFrame& frame) override
    {
        if (! isPresentable() || ! pipelineReady || device == nullptr || context == nullptr)
            return false;

        auto& meshes = ensureMeshes (frame);
        if (meshes.empty())
            return false;

        context->OMSetRenderTargets (1, renderTarget.GetAddressOf(), depthStencilView.Get());

        const FLOAT clearValues[4] = { frame.backgroundColour[0], frame.backgroundColour[1],
                                       frame.backgroundColour[2], frame.backgroundColour[3] };
        context->ClearRenderTargetView (renderTarget.Get(), clearValues);
        if (depthStencilView != nullptr)
            context->ClearDepthStencilView (depthStencilView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);

        D3D11_VIEWPORT viewport {};
        viewport.Width = static_cast<FLOAT> (width);
        viewport.Height = static_cast<FLOAT> (height);
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        context->RSSetViewports (1, &viewport);
        context->IASetInputLayout (inputLayout.Get());
        context->IASetPrimitiveTopology (D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader (vertexShader.Get(), nullptr, 0);
        context->PSSetShader (pixelShader.Get(), nullptr, 0);
        context->VSSetConstantBuffers (0, 1, constantBuffer.GetAddressOf());
        context->PSSetConstantBuffers (0, 1, constantBuffer.GetAddressOf());
        context->RSSetState (rasterizerState.Get());
        context->OMSetDepthStencilState (depthState.Get(), 0);

        bool drewAny = false;
        for (const auto& draw : frame.draws)
        {
            if (draw.meshIndex >= meshes.size())
                continue;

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
            const auto uniforms = directx::packSceneUniforms (
                frame.viewProjection.data(), draw.model.data(), draw.normalMatrix.data(),
                draw.baseColour.data(), draw.highlightColour.data(), packedParams,
                static_cast<float> (draw.material), frame.textureWeights.data(), globals,
                frame.lightDirection.data());

            D3D11_MAPPED_SUBRESOURCE mapped {};
            if (FAILED (context->Map (constantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
                return false;
            std::memcpy (mapped.pData, &uniforms, sizeof (uniforms));
            context->Unmap (constantBuffer.Get(), 0);

            const auto& mesh = meshes[draw.meshIndex];
            UINT stride = mesh.vertexStride;
            UINT offset = 0;
            context->IASetVertexBuffers (0, 1, mesh.vertexBuffer.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer (mesh.indexBuffer.Get(), mesh.indexFormat, 0);
            context->DrawIndexedInstanced (mesh.indexCount, 1, 0, 0, 0);
            drewAny = true;
        }

        return drewAny;
    }

    void clear (juce::Colour colour) override
    {
        clearColour = colour;

        if (! isPresentable() || renderTarget == nullptr)
            return;

        const FLOAT values[4] = { colour.getFloatRed(), colour.getFloatGreen(),
                              colour.getFloatBlue(), colour.getFloatAlpha() };
        context->OMSetRenderTargets (1, renderTarget.GetAddressOf(), nullptr);
        context->ClearRenderTargetView (renderTarget.Get(), values);
    }

    void endFrame() override
    {
        if (! isPresentable())
            return;

        const auto result = swapChain->Present (static_cast<UINT> (vsyncInterval), 0);

        // DXGI_STATUS_OCCLUDED means the host minimised the editor: not an
        // error, and the frame is simply not shown.
        if (result == DXGI_STATUS_OCCLUDED)
            return;

        if (FAILED (result))
        {
            // A device removal is terminal. Leaving a dead device in place means
            // every later frame "succeeds" while drawing nothing.
            shutdown();
            failure = "DirectX 11: device removed";
        }
    }

    bool isInitialised() const noexcept override { return initialised; }

    juce::String status() const override
    {
        if (! initialised)
            return failure;

        return "DirectX 11 on feature level "
             + juce::String (static_cast<int> (featureLevel >> 12)) + "."
             + juce::String (static_cast<int> ((featureLevel >> 8) & 0xf));
    }

private:
    bool fail (juce::String reason)
    {
        failure = std::move (reason);
        return false;
    }

    struct Mesh
    {
        ComPtr<ID3D11Buffer> vertexBuffer;
        ComPtr<ID3D11Buffer> indexBuffer;
        DXGI_FORMAT indexFormat = DXGI_FORMAT_R32_UINT;
        UINT vertexStride = 0;
        UINT indexCount = 0;
    };
    // Uploads the frame's shared meshes once, the way the Sokol backend does:
    // frame.meshes is immutable and shared across frames, so the upload is
    // keyed on its address and skipped while gpuMeshes holds that topology.
    // drawScene() reads gpuMeshes through uploaded(), which is what the old
    // undeclared ensureMeshes(frame) call was reaching for.
    std::vector<Mesh>& ensureMeshes (const SceneFrame& frame)
    {
        if (uploadedFrom == frame.meshes.get() && ! gpuMeshes.empty())
            return gpuMeshes;

        gpuMeshes.clear();
        uploadedFrom = frame.meshes.get();

        if (! frame.meshes)
            return gpuMeshes;

        gpuMeshes.reserve (frame.meshes->size());

        for (const auto& geometry : *frame.meshes)
        {
            if (geometry.indices.empty() || geometry.vertices.empty())
                continue;

            Mesh mesh;
            mesh.vertexStride = static_cast<UINT> (sizeof (SceneVertex));
            mesh.indexCount = static_cast<UINT> (geometry.indices.size());
            mesh.indexFormat = DXGI_FORMAT_R32_UINT;

            D3D11_BUFFER_DESC vertexDesc {};
            vertexDesc.ByteWidth = static_cast<UINT> (geometry.vertices.size() * sizeof (SceneVertex));
            vertexDesc.Usage = D3D11_USAGE_IMMUTABLE;
            vertexDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA vertexData {};
            vertexData.pSysMem = geometry.vertices.data();

            D3D11_BUFFER_DESC indexDesc {};
            indexDesc.ByteWidth = static_cast<UINT> (geometry.indices.size() * sizeof (std::uint32_t));
            indexDesc.Usage = D3D11_USAGE_IMMUTABLE;
            indexDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
            D3D11_SUBRESOURCE_DATA indexData {};
            indexData.pSysMem = geometry.indices.data();

            if (FAILED (device->CreateBuffer (&vertexDesc, &vertexData, &mesh.vertexBuffer))
                || FAILED (device->CreateBuffer (&indexDesc, &indexData, &mesh.indexBuffer)))
            {
                gpuMeshes.clear();
                uploadedFrom = nullptr;
                return gpuMeshes;
            }

            gpuMeshes.push_back (std::move (mesh));
        }

        return gpuMeshes;
    }

    bool createRenderTarget()
    {
        ComPtr<ID3D11Texture2D> backBuffer;
        if (swapChain == nullptr || device == nullptr)
            return false;

        if (FAILED (swapChain->GetBuffer (0, IID_PPV_ARGS (&backBuffer)))
            || FAILED (device->CreateRenderTargetView (backBuffer.Get(), nullptr, &renderTarget)))
            return false;

        D3D11_TEXTURE2D_DESC depthDesc {};
        depthDesc.Width = static_cast<UINT> (width);
        depthDesc.Height = static_cast<UINT> (height);
        depthDesc.MipLevels = 1;
        depthDesc.ArraySize = 1;
        depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.Usage = D3D11_USAGE_DEFAULT;
        depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

        return SUCCEEDED (device->CreateTexture2D (&depthDesc, nullptr, &depthStencilTexture))
            && SUCCEEDED (device->CreateDepthStencilView (depthStencilTexture.Get(), nullptr, &depthStencilView));
    }

    bool createScenePipeline()
    {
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

        if (FAILED (device->CreateVertexShader (vertexBlob->GetBufferPointer(),
                                                vertexBlob->GetBufferSize(), nullptr, &vertexShader))
            || FAILED (device->CreatePixelShader (pixelBlob->GetBufferPointer(),
                                                  pixelBlob->GetBufferSize(), nullptr, &pixelShader)))
            return false;

        const D3D11_INPUT_ELEMENT_DESC elements[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        if (FAILED (device->CreateInputLayout (elements, 2, vertexBlob->GetBufferPointer(),
                                               vertexBlob->GetBufferSize(), &inputLayout)))
            return false;

        D3D11_BUFFER_DESC constantDesc {};
        constantDesc.ByteWidth = static_cast<UINT> (sizeof (directx::SceneUniforms));
        constantDesc.Usage = D3D11_USAGE_DYNAMIC;
        constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        constantDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED (device->CreateBuffer (&constantDesc, nullptr, &constantBuffer)))
            return false;

        D3D11_RASTERIZER_DESC rasterDesc {};
        rasterDesc.FillMode = D3D11_FILL_SOLID;
        rasterDesc.CullMode = D3D11_CULL_NONE;
        rasterDesc.DepthClipEnable = TRUE;
        if (FAILED (device->CreateRasterizerState (&rasterDesc, &rasterizerState)))
            return false;

        D3D11_DEPTH_STENCIL_DESC depthDesc {};
        depthDesc.DepthEnable = TRUE;
        depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        depthDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        if (FAILED (device->CreateDepthStencilState (&depthDesc, &depthState)))
            return false;

        pipelineReady = true;
        return true;
    }

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain1> swapChain;
    ComPtr<ID3D11RenderTargetView> renderTarget;
    ComPtr<ID3D11DepthStencilView> depthStencilView;
    ComPtr<ID3D11InputLayout> inputLayout;
    ComPtr<ID3D11Buffer> constantBuffer;
    ComPtr<ID3D11RasterizerState> rasterizerState;
    ComPtr<ID3D11Texture2D> depthStencilTexture;
    ComPtr<ID3D11DepthStencilState> depthState;
    ComPtr<ID3D11VertexShader> vertexShader;
    ComPtr<ID3D11PixelShader> pixelShader;
    bool pipelineReady = false;
    HWND childWindow = nullptr;
    D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
    juce::Point<int> position;
    juce::Colour clearColour;
    juce::String failure;
    int width = 1;
    int height = 1;
    int vsyncInterval = 1;
    bool initialised = false;


    std::vector<Mesh> gpuMeshes;
    const std::vector<SceneMesh>* uploadedFrom = nullptr;
};
}

std::unique_ptr<NativeRenderer> createD3D11Renderer()
{
    return std::make_unique<D3D11Renderer>();
}
}
#else
namespace j37::render
{
std::unique_ptr<NativeRenderer> createD3D11Renderer() { return {}; }
}
#endif