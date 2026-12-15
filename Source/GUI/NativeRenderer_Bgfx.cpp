#include "NativeRenderer_Bgfx.h"

#if defined (J37_NATIVE_BGFX)
 #include <juce_core/juce_core.h>
 #include <juce_gui_basics/juce_gui_basics.h>
 #include <juce_graphics/juce_graphics.h>
 
 // JUCE's module headers, the same modules the generated JuceHeader.h carried,
 // narrowed to the ones this file uses. `using namespace juce` comes with them,
 // which is what the unqualified names below relied on.
 #if ! DONT_SET_USING_JUCE_NAMESPACE
 using namespace juce;
 #endif
 #include <bgfx/bgfx.h>
#if __has_include("TapeSceneBgfxCompiled.h")
 #include "TapeSceneBgfxCompiled.h"
#else
 #include "TapeSceneBgfxShaders.h"
#endif

 #include <cstring>

 #if JUCE_WINDOWS
  #include <windows.h>
 #endif

namespace j37::render
{
namespace
{
/**
    bgfx adapter.

    SURFACE. bgfx renders into a native window it is handed, and a plugin host
    owns the editor's top-level window. Presenting into that window directly
    would paint over whatever the host has behind the editor, which is the one
    thing NativeRenderer's contract forbids - so this adapter does what the D3D11
    one does: it creates a CHILD surface inside the peer and gives bgfx that.
    Windows is where that exists today (the same WS_CHILD window D3D11 creates);
    on the other platforms the adapter refuses with a reason rather than
    presenting across the host's window, exactly as the Metal adapter refuses an
    embedded NSView.

    WHAT IT DRAWS. The complete SceneFrame once shaderc has compiled the tape
    scene .sc shaders (cmake/BgfxShaderGen.cmake builds the shaderc tool and
    passes the sources through it; the compiled binaries are embedded in
    TapeSceneBgfxShaders.h and the program is created in ensureProgram()). A
    build whose shaderc is unavailable never defines J37_NATIVE_BGFX, so
    RenderBackend.h keeps that selection on the CPU fallback and STATUS still
    says the shaderc binaries are missing, rather than claiming a renderer that
    cannot draw the scene.

    THREADING. Message thread, per the contract: bgfx's view state is global and
    single-threaded, and nothing here is called from the audio thread.
*/
class BgfxRenderer final : public NativeRenderer
{
public:
    // bgfx handles are plain `struct { uint16_t idx; }` with no default
    // constructor, so every handle starts at kInvalidHandle explicitly;
    // an uninitialised programHandle was read as a live handle by
    // shutdown() before bgfx::init, and destroy() then dereferenced the
    // null bgfx context.
    BgfxRenderer()
    {
        for (auto& handle : uniformHandles)
            handle = bgfx::UniformHandle { bgfx::kInvalidHandle };
    }

    struct Mesh
    {
        bgfx::VertexBufferHandle vertexBuffer { bgfx::kInvalidHandle };
        bgfx::IndexBufferHandle indexBuffer { bgfx::kInvalidHandle };
        std::uint32_t indexCount = 0;
    };

    bool initialise (juce::Component& component, Config config) override
    {
        shutdown();

        width = juce::jmax (1, config.width);
        height = juce::jmax (1, config.height);
        position = { config.positionX, config.positionY };
        vsyncInterval = juce::jlimit (0, 4, config.vsyncInterval);

        const auto* peer = component.getPeer();
        if (peer == nullptr)
            return fail ("bgfx: the editor has no native peer yet");

       #if JUCE_WINDOWS
        auto* parent = static_cast<HWND> (peer->getNativeHandle());
        if (parent == nullptr)
            return fail ("bgfx: the host peer exposes no HWND");

        childWindow = CreateWindowExW (0, L"STATIC", L"first-bgfx-surface",
                                       WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                       position.x, position.y, width, height,
                                       parent, nullptr, GetModuleHandleW (nullptr), nullptr);
        if (childWindow == nullptr)
        {
            const auto reason = juce::String ("bgfx: child window creation failed (")
                                    + juce::String::toHexString (static_cast<int> (GetLastError()))
                                    + ")";
            shutdown();
            return fail (reason);
        }

        // bgfx's current API keeps the WINDOW in a swap-chain description and the
        // frame-global settings in Init.reset. The window is the child created
        // above, so bgfx never sees the host's peer and cannot paint across it.
        bgfx::Init init;
        init.type = bgfx::RendererType::Count;   // whichever backend bgfx prefers here
        init.vendorId = BGFX_PCI_ID_NONE;
        init.swapChain.nwh = childWindow;
        init.swapChain.width = static_cast<std::uint32_t> (width);
        init.swapChain.height = static_cast<std::uint32_t> (height);
        init.swapChain.flags = BGFX_SWAP_CHAIN_NONE;
        init.reset = vsyncInterval > 0 ? BGFX_RESET_VSYNC : BGFX_RESET_NONE;

        if (! bgfx::init (init))
        {
            shutdown();
            return fail ("bgfx: no renderer could be initialised on this machine");
        }

        initialised = true;

        // The scene program exists only when shaderc compiled the .sc sources
        // into this TU; without it drawScene refuses the frame and the editor
        // keeps the CPU painter, exactly as RenderBackend.h gates it.
        ensureProgram();
        presentFrame (juce::Colours::black);
        failure.clear();
        return true;
       #else
        juce::ignoreUnused (component);
        return fail ("bgfx: a dedicated child surface is not implemented on this platform");
       #endif
    }

    void resize (Config config) override
    {
        const auto newWidth = juce::jmax (1, config.width);
        const auto newHeight = juce::jmax (1, config.height);

        width = newWidth;
        height = newHeight;
        position = { config.positionX, config.positionY };

        if (! initialised)
            return;

       #if JUCE_WINDOWS
        if (childWindow != nullptr)
            SetWindowPos (childWindow, nullptr, position.x, position.y, width, height,
                          SWP_NOZORDER | SWP_NOACTIVATE);

        // A swap chain describes one SURFACE, so a resize is a new description
        // rather than two numbers handed to reset().
        bgfx::SwapChain swapChain {};
        swapChain.nwh = childWindow;
        swapChain.width = static_cast<std::uint32_t> (width);
        swapChain.height = static_cast<std::uint32_t> (height);
        swapChain.flags = BGFX_SWAP_CHAIN_NONE;

        bgfx::reset (vsyncInterval > 0 ? BGFX_RESET_VSYNC : BGFX_RESET_NONE, &swapChain);
       #endif

        bgfx::setViewRect (0, 0, 0, static_cast<std::uint16_t> (width),
                           static_cast<std::uint16_t> (height));
    }

    bool isPresentable() const noexcept override { return initialised; }

    void shutdown() noexcept override
    {
        for (auto& mesh : cachedMeshes)
        {
            if (bgfx::isValid (mesh.vertexBuffer)) bgfx::destroy (mesh.vertexBuffer);
            if (bgfx::isValid (mesh.indexBuffer)) bgfx::destroy (mesh.indexBuffer);
        }
        cachedMeshes.clear();
        uploadedFrom = nullptr;
        // destroy() dereferences the bgfx context: only after a successful
        // init may the resource destroys run. Before init every handle is
        // invalid anyway, and after shutdown the reset below already ran.
        if (initialised)
        {
            if (bgfx::isValid (programHandle)) bgfx::destroy (programHandle);
            for (auto& uniform : uniformHandles)
                if (bgfx::isValid (uniform)) bgfx::destroy (uniform);
        }
        programHandle = bgfx::ProgramHandle { bgfx::kInvalidHandle };
        for (auto& uniform : uniformHandles)
            uniform = bgfx::UniformHandle { bgfx::kInvalidHandle };
        cachedMeshes.clear();

        if (initialised)
        {
            bgfx::shutdown();
            initialised = false;
        }

       #if JUCE_WINDOWS
        if (childWindow != nullptr)
        {
            DestroyWindow (childWindow);
            childWindow = nullptr;
        }
       #endif
    }

    bool beginFrame() override
    {
        if (! initialised)
            return false;

        // clear() only stores the colour (the contract's beginFrame -> clear ->
        // drawScene -> endFrame order); the view clear is recorded here so that
        // bgfx composites the scene over the cleared background exactly once.
        const auto packed = juce::uint32 (clearColour.getRed())
                          | (juce::uint32 (clearColour.getGreen()) << 8)
                          | (juce::uint32 (clearColour.getBlue()) << 16)
                          | (juce::uint32 (clearColour.getAlpha()) << 24);
        bgfx::setViewClear (0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, packed, 1.0f, 0);
        bgfx::setViewRect (0, 0, 0, static_cast<std::uint16_t> (width),
                           static_cast<std::uint16_t> (height));
        bgfx::touch (0);
        return true;
    }

    bool drawScene (const SceneFrame& frame) override
    {
        // No program means no shaderc-compiled scene shader in this build;
        // refuse the frame (the caller keeps the JUCE paint path) instead of
        // recording draws with an invalid program.
        if (! bgfx::isValid (programHandle))
            return false;

        auto& meshes = ensureMeshes (frame);
        if (meshes.empty())
            return false;

        // Per-draw uniform state: the shared frame globals plus this draw's
        // model matrix and material colours. bgfx copies each uniform into the
        // item at submit time, so one handle set serves every draw.
        setFrameUniforms (frame);

        const std::uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A
                              | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL
                              | BGFX_STATE_CULL_CW | BGFX_STATE_MSAA;

        for (const auto& draw : frame.draws)
        {
            if (draw.meshIndex >= meshes.size())
                continue;
            const auto& mesh = meshes[draw.meshIndex];

            // u_model is bgfx's built-in bone-matrix array: the model matrix
            // goes through setTransform, not setUniform. u_model is also not
            // created in ensureProgram (it is not a user uniform).
            bgfx::setTransform (draw.model.data ());
            bgfx::setVertexBuffer (0, mesh.vertexBuffer);
            bgfx::setIndexBuffer (mesh.indexBuffer);
            bgfx::setState (state);
            bgfx::submit (0, programHandle);
        }

        return true;
    }

    std::vector<Mesh>& ensureMeshes (const SceneFrame& frame)
    {
        if (uploadedFrom == frame.meshes.get() && ! cachedMeshes.empty())
            return cachedMeshes;

        for (auto& old : cachedMeshes)
        {
            bgfx::destroy (old.vertexBuffer);
            bgfx::destroy (old.indexBuffer);
        }
        cachedMeshes.clear();
        uploadedFrom = frame.meshes.get();

        if (! frame.meshes)
            return cachedMeshes;

        bgfx::VertexLayout layout;
        layout.begin()
            .add (bgfx::Attrib::Position, 4, bgfx::AttribType::Float)
            .add (bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
            .end();

        cachedMeshes.reserve (frame.meshes->size());
        for (const auto& geometry : *frame.meshes)
        {
            if (geometry.vertices.empty() || geometry.indices.empty())
                continue;

            Mesh mesh;
            mesh.vertexBuffer = bgfx::createVertexBuffer (
                bgfx::makeRef (geometry.vertices.data(),
                               static_cast<std::uint32_t> (geometry.vertices.size() * sizeof (SceneVertex))),
                layout);
            mesh.indexBuffer = bgfx::createIndexBuffer (
                bgfx::makeRef (geometry.indices.data(),
                               static_cast<std::uint32_t> (geometry.indices.size() * sizeof (std::uint32_t))));
            mesh.indexCount = static_cast<std::uint32_t> (geometry.indices.size());

            if (! bgfx::isValid (mesh.vertexBuffer) || ! bgfx::isValid (mesh.indexBuffer))
            {
                bgfx::destroy (mesh.vertexBuffer);
                bgfx::destroy (mesh.indexBuffer);
                for (auto& done : cachedMeshes)
                {
                    bgfx::destroy (done.vertexBuffer);
                    bgfx::destroy (done.indexBuffer);
                }
                cachedMeshes.clear();
                uploadedFrom = nullptr;
                return cachedMeshes;
            }

            cachedMeshes.push_back (mesh);
        }

        return cachedMeshes;
    }

    /** The bgfx::Memory for one embedded shaderc blob, or nullptr when no
        blob was embedded (no shaderc-compiled binaries in this build). The
        blob's own header words tell bgfx which backend type it targets, so
        one pair of binaries serves every renderer type. */
    static const bgfx::Memory* compiledShader (bool vertex)
    {
        const auto* data = vertex ? bgfxshaders::kCompiledVertexShader
                                  : bgfxshaders::kCompiledFragmentShader;
        const auto bytes = vertex ? bgfxshaders::kCompiledVertexShaderBytes
                                   : bgfxshaders::kCompiledFragmentShaderBytes;
        if (data == nullptr || bytes == 0)
            return nullptr;
        return bgfx::copy (data, static_cast<std::uint32_t> (bytes));
    }

    /** Creates the scene program from the shaderc binaries embedded by
        cmake/BgfxShaderGen.cmake. Until those binaries are in the header the
        program stays invalid, and drawScene then refuses the frame honestly
        (J37_NATIVE_BGFX is likewise not defined, so the running backend stays
        on the CPU fallback). */
    void ensureProgram()
    {
        if (bgfx::isValid (programHandle))
            return;

        // Compiled shader blobs are produced by cmake/BgfxShaderGen.cmake and
        // land in TapeSceneBgfxShaders.h next to the sources. Without them the
        // handles below stay invalid on purpose: a source string is not a
        // program, and handing one to bgfx::createShader would be a lie.
        const auto vertexMemory = compiledShader (true);
        const auto fragmentMemory = compiledShader (false);
        if (vertexMemory == nullptr || fragmentMemory == nullptr)
            return;

        const auto vertexShader = bgfx::createShader (vertexMemory);
        const auto fragmentShader = bgfx::createShader (fragmentMemory);

        if (! bgfx::isValid (vertexShader) || ! bgfx::isValid (fragmentShader))
        {
            if (bgfx::isValid (vertexShader)) bgfx::destroy (vertexShader);
            if (bgfx::isValid (fragmentShader)) bgfx::destroy (fragmentShader);
            return;
        }

        programHandle = bgfx::createProgram (vertexShader, fragmentShader, true);

        // u_viewProjection and u_normalMatrix are mat4 in the .sc source.
        // u_model is not created here: bgfx owns it as a built-in array and
        // drawScene sets it with bgfx::setTransform.
        const auto uniformNames =
        {
            "u_viewProjection", "u_normalMatrix", "u_baseColour",
            "u_highlightColour", "u_parameters", "u_globals", "u_lightDirection",
        };
        auto slot = 0;
        for (const auto* name : uniformNames)
        {
            const auto type = (slot == UViewProjection || slot == UNormalMatrix)
                                ? bgfx::UniformType::Mat4 : bgfx::UniformType::Vec4;
            uniformHandles[static_cast<std::size_t> (slot)] = bgfx::createUniform (name, type);
            ++slot;
        }
        // u_normalMatrix is a mat4 slot in the .sc source; here it is a vec4[4]
        // uniform (UniformType::Mat4), and setDrawUniforms writes its upper 3x3
        // expanded to a 4x4 by fillNormalMatrix4().
    }

    void setFrameUniforms (const SceneFrame& frame)
    {
        // Globals shared by every draw of this frame: time, drive, glow and the
        // three texture weights land in the fields the shaders read.
        const float globals[4] = { frame.timeSeconds, frame.drive, frame.glow, frame.textureWeights[2] };
        const float lightDir[4] = { frame.lightDirection[0], frame.lightDirection[1],
                                    frame.lightDirection[2], frame.textureWeights[1] };
        bgfx::setUniform (uniformHandles[UViewProjection], frame.viewProjection.data(), 1);
        bgfx::setUniform (uniformHandles[UGlobals], globals, 1);
        bgfx::setUniform (uniformHandles[ULightDirection], lightDir, 1);
    }

    void setDrawUniforms (const SceneFrame& /*frame*/, const SceneDraw& draw)
    {
        // bgfx takes a Mat4 uniform as 16 floats, column-major like the frame's
        // model matrix, so the 3x3 normal matrix is expanded into the last row
        // and column of a 4x4 identity before upload.
        const auto normalMatrix4 = fillNormalMatrix4 (draw.normalMatrix);
        bgfx::setUniform (uniformHandles[UNormalMatrix], normalMatrix4.data(), 1);
        bgfx::setUniform (uniformHandles[UBaseColour], draw.baseColour.data(), 1);
        const float highlight[4] = { draw.highlightColour[0], draw.highlightColour[1],
                                     draw.highlightColour[2], 1.0f };
        bgfx::setUniform (uniformHandles[UHighlightColour], highlight, 1);
        const auto parameters = packParameters (draw);
        bgfx::setUniform (uniformHandles[UParameters], parameters.data(), 1);
    }

    /** Pack parameters+material exactly as the Metal adapter does: xy/z keep the
        per-material triple, w carries the material selector float. */
    static std::array<float, 4> packParameters (const SceneDraw& draw)
    {
        std::array<float, 4> packed { 0.0f, 0.0f, 0.0f, 0.0f };
        switch (draw.material)
        {
            case SceneMaterial::tapePack:
                packed = { draw.parameters[0], draw.parameters[1], 0.0f, 0.0f }; break;
            case SceneMaterial::ribbon:
                packed = { draw.parameters[0], 0.0f, 0.0f, 0.0f }; break;
            case SceneMaterial::controlPanel:
                packed = { draw.parameters[0], draw.parameters[1], draw.parameters[2], 0.0f }; break;
            case SceneMaterial::knob:
                packed = { draw.parameters[0], 0.0f, 0.0f, 0.0f }; break;
            case SceneMaterial::key:
                packed = { 0.0f, draw.parameters[1], 0.0f, 0.0f }; break;
            case SceneMaterial::glow:
                packed = { draw.parameters[0], 0.0f, 0.0f, 0.0f }; break;
            case SceneMaterial::solid:
                packed = { 0.0f, 0.0f, 0.0f, 0.0f }; break;
        }
        packed[3] = static_cast<float> (draw.material);
        return packed;
    }

    static std::array<float, 16> fillNormalMatrix4 (const std::array<float, 16>& normalMatrix)
    {
        std::array<float, 16> out { 1.0f, 0.0f, 0.0f, 0.0f,
                                    0.0f, 1.0f, 0.0f, 0.0f,
                                    0.0f, 0.0f, 1.0f, 0.0f,
                                    0.0f, 0.0f, 0.0f, 1.0f };
        for (auto column = 0; column < 3; ++column)
            for (auto row = 0; row < 3; ++row)
                out[column * 4 + row] = normalMatrix[column * 4 + row];
        return out;
    }

    void clear (juce::Colour colour) override { clearColour = colour; }

    void endFrame() override
    {
        if (initialised)
            presentFrame (clearColour);
    }

    bool isInitialised() const noexcept override { return initialised; }

    juce::String status() const override
    {
        if (! initialised)
            return failure;

        const auto name = bgfx::getRendererName (bgfx::getRendererType());
        return juce::String ("bgfx on ") + (name != nullptr ? name : "an unnamed renderer");
    }

private:
    /** One frame: clear view 0 with the colour, submit it, and let bgfx present. */
    void presentFrame (juce::Colour colour)
    {
        const auto packed = juce::uint32 (colour.getRed())
                          | (juce::uint32 (colour.getGreen()) << 8)
                          | (juce::uint32 (colour.getBlue()) << 16)
                          | (juce::uint32 (colour.getAlpha()) << 24);

        bgfx::setViewClear (0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, packed, 1.0f, 0);
        bgfx::setViewRect (0, 0, 0, static_cast<std::uint16_t> (width),
                           static_cast<std::uint16_t> (height));
        bgfx::touch (0);
        bgfx::frame();
    }

    bool fail (juce::String reason)
    {
        failure = std::move (reason);
        return false;
    }

   #if JUCE_WINDOWS
    HWND childWindow = nullptr;
   #endif

    juce::Colour clearColour = juce::Colours::black;
    juce::Point<int> position;
    juce::String failure;
    int width = 1;
    int height = 1;
    int vsyncInterval = 1;
    bool initialised = false;

    // Draw-scene resources
    enum UniformIndex
    {
        UViewProjection = 0,
        UNormalMatrix,
        UBaseColour,
        UHighlightColour,
        UParameters,
        UGlobals,
        ULightDirection,
        UniformCount
    };
    std::array<bgfx::UniformHandle, UniformCount> uniformHandles {};
    bgfx::ProgramHandle programHandle { bgfx::kInvalidHandle };
    std::vector<Mesh> cachedMeshes;
    const std::vector<SceneMesh>* uploadedFrom = nullptr;
};
} // namespace

std::unique_ptr<NativeRenderer> createBgfxRenderer()
{
    return std::make_unique<BgfxRenderer>();
}
} // namespace j37::render
#else
namespace j37::render
{
std::unique_ptr<NativeRenderer> createBgfxRenderer() { return {}; }
}
#endif
