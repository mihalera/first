#include "NativeRenderer_Sokol.h"

#if defined (J37_NATIVE_SOKOL)
 #include <juce_core/juce_core.h>
 #include <juce_gui_basics/juce_gui_basics.h>
 #include <juce_graphics/juce_graphics.h>
 #include <juce_opengl/juce_opengl.h>
 
 // JUCE's module headers, the same modules the generated JuceHeader.h carried,
 // narrowed to the ones this file uses. `using namespace juce` comes with them,
 // which is what the unqualified names below relied on.
 #if ! DONT_SET_USING_JUCE_NAMESPACE
 using namespace juce;
 #endif

 // The declarations only: sokol_gfx's implementation lives in
 // Source/GUI/SokolGfxImpl.cpp, which is compiled without JUCE because JUCE wraps
 // the GL headers in a namespace and sokol wants them at global scope. The
 // backend choice is shared through SokolBackend.h so the two cannot disagree.
// 
 // sokol_gfx is a command recorder here, not a windowing layer: the surface this
 // adapter draws into is JUCE's OpenGLContext, attached to the scene component.
// sokol_app.h is deliberately NOT used - it is sokol's own window and event
 // system, and JUCE already is one. For the same reason the util/ headers that
 // build on it are not compiled in either: sokol_imgui.h and sokol_gfx_imgui.h
 // are Dear ImGui front-ends and this project vendors no Dear ImGui, and
 // sokol_framebuffer.h is a C99 CPU pixel canvas whose 2D primitives this 3D
 // scene never draws.
 // The diagnostic switch and its sink. JUCE-free and header-only, so the trace the
 // hooks below write goes to the same file the shutdown watchdog writes to.
 #include "Diagnostics/DiagCore.h"

 #include "SceneUniforms.h"
 #include "SokolBackend.h"
 #include <sokol_gfx.h>
 //  sokol_gfx includes sokol_log.h already; naming it here says which header the
 //  logger below belongs to.
 #include <sokol_log.h>

 #include <algorithm>
 #include <atomic>
 #include <cmath>
 #include <cstdint>
 #include <cstddef>
 #include <limits>
 #include <mutex>
 #include <utility>
 #include <vector>

namespace j37::render
{
namespace
{
std::atomic<bool> sokolContextClaimed { false };

//==============================================================================
//  sokol's introspection surfaces: the trace hooks, the frame statistics and the
//  feature and limit queries.
//
//  All three are in the pinned header and none of them was used, which is why a
//  report of "the scene draws wrong on this machine" had nothing to say about what
//  that machine CAN do. They are installed only when the diagnostic switch is on
//  (MIBOX_DIAG=1): a shipping build installs no hook at all, so the per-call
//  callback cost does not exist and nothing is written to the trace file.
//==============================================================================
namespace sokolTrace
{
bool installed = false;
int commitsSinceReport = 0;

/** One line into the diagnostic sink. `note` copies, so a temporary String is
    safe here - and this only ever runs with the switch on. */
void line (const juce::String& text) noexcept
{
    j37diag::note (text.toStdString());
}

void failBufferHook (sg_buffer, void*) noexcept
{
    line ("sokol: buffer creation failed");
}

void failShaderHook (sg_shader, void*) noexcept
{
    line ("sokol: shader creation failed");
}

void failPipelineHook (sg_pipeline, void*) noexcept
{
    line ("sokol: pipeline creation failed");
}

/** One line per sixty committed frames. The counters come from sokol's own
    per-frame statistics rather than from a second set of counters kept in the
    hooks: the library already counts what it was asked to do, and two tallies of
    the same thing could only disagree. */
void commitHook (void*) noexcept
{
    if (++commitsSinceReport < 60)
        return;

    commitsSinceReport = 0;

    const auto& frame = sg_query_stats().cur_frame;

    line (juce::String ("sokol: frame ") + juce::String (static_cast<int> (frame.frame_index))
          + " passes=" + juce::String (static_cast<int> (frame.num_passes))
          + " pipelines=" + juce::String (static_cast<int> (frame.num_apply_pipeline))
          + " bindings=" + juce::String (static_cast<int> (frame.num_apply_bindings))
          + " uniform_blocks=" + juce::String (static_cast<int> (frame.num_apply_uniforms))
          + " draws=" + juce::String (static_cast<int> (frame.num_draw)));
}

/** What this device is and what it can do, once per context. */
void reportCapabilities (const char* backend) noexcept
{
    if (! j37diag::enabled())
        return;

    const auto features = sg_query_features();
    const auto limits = sg_query_limits();
    const auto yesNo = [] (bool on) { return on ? "yes" : "no"; };

    line (juce::String ("sokol: backend ") + backend
          + " origin_top_left=" + yesNo (features.origin_top_left)
          + " clamp_to_border=" + yesNo (features.image_clamp_to_border)
          + " mrt=" + yesNo (features.mrt_independent_blend_state)
          + " compute=" + yesNo (features.compute)
          + " msaa_texture_bindings=" + yesNo (features.msaa_texture_bindings));

    line (juce::String ("sokol: limits max_image_2d=")
          + juce::String (limits.max_image_size_2d)
          + " max_vertex_attrs=" + juce::String (limits.max_vertex_attrs)
          + " max_color_attachments=" + juce::String (limits.max_color_attachments)
          + " max_texture_bindings=" + juce::String (limits.max_texture_bindings_per_stage));
}

/** Installs the hooks and turns the statistics on - once per device, and only
    with the switch on. */
void install() noexcept
{
    if (! j37diag::enabled() || installed)
        return;

    sg_trace_hooks hooks {};
    hooks.fail_buffer = failBufferHook;
    hooks.fail_shader = failShaderHook;
    hooks.fail_pipeline = failPipelineHook;
    hooks.commit = commitHook;

    sg_install_trace_hooks (&hooks);
    sg_enable_stats();

    installed = true;
    commitsSinceReport = 0;
    line ("sokol: trace hooks and frame statistics installed");
}

/** The device is gone, so the hooks installed on it are gone too: the next
    context must install its own. */
void reset() noexcept
{
    installed = false;
    commitsSinceReport = 0;
}

} // namespace sokolTrace

/** sokol_gfx's log sink.

    Sokol reports through this callback and through nothing else: a validation
    failure logs its reason here and then panics, so with no logger installed the
    reason is discarded and the process dies in abort() with only the CRT's
    dialog to show for it.

    The message goes to two places, and they are not the same place:

    - sokol_log.h's own slog_func writes to the platform's logging system - stderr
      plus OutputDebugStringA() on Windows, logcat on Android, syslog on Apple -
      which is what a debugger or a device log shows. It also owns the long-form
      spelling of the level and the item id for that sink; the trace below keeps
      only the one-word severity it needs.
    - the diagnostic trace gets a copy when the switch is on. A host's stderr is
      not the file a support report carries: it goes wherever the host sends it,
      which for a plugin is usually nowhere, and the validation layer's own words
      are the one thing worth having when a renderer dies on someone else's
      machine. That line carries the severity as well: a trace where a panic and
      an info message read alike is a trace that cannot be triaged.

    THE TRACE GOES FIRST. slog_func calls abort() for log level 0, so anything
    written after it is written by a process that is already dying - and a panic
    is exactly the message a support report cannot do without. The order is not
    cosmetic: swap these two and the trace loses its only fatal line. */
void sokolLog (const char* tag, uint32_t logLevel, uint32_t logItemId,
               const char* messageOrNull, uint32_t lineNr,
               const char* fileNameOrNull, void* userData)
{
    if (j37diag::enabled())
    {
        //  sokol_log.h formats its own severity word for the platform sink; the
        //  trace needs the same distinction in one short token, because the
        //  difference between "panic" and "warning" is the whole reason the line
        //  is read.
        const char* level = logLevel == 0 ? "panic" : logLevel == 1 ? "error"
                            : logLevel == 2 ? "warning"
                                           : "info";

        juce::String text;
        text << "sokol_gfx " << tag << ' ' << level;

        if (messageOrNull != nullptr)
            text << ": " << messageOrNull;

        text << " (id " << static_cast<int> (logItemId) << ')';

        if (fileNameOrNull != nullptr)
            text << " at " << fileNameOrNull << ':' << static_cast<int> (lineNr);

        //  note() closes its stream before returning, so the line survives the
        //  abort() that follows.
        j37diag::note (text.toStdString());
    }

    slog_func (tag, logLevel, logItemId, messageOrNull, lineNr, fileNameOrNull, userData);
}

#if defined (SOKOL_GLES3)
 #define J37_SOKOL_SHADER_VERSION "#version 300 es\nprecision highp float;\n"
 constexpr auto sceneDepthFormat = SG_PIXELFORMAT_DEPTH;
#else
 #define J37_SOKOL_SHADER_VERSION "#version 330 core\n"
   constexpr auto sceneDepthFormat = SG_PIXELFORMAT_DEPTH_STENCIL;
#endif

/** The MSAA the adapter asks for when the device can give it. */
inline constexpr int sceneMsaaSamples = 4;

/** How many samples the scene is actually rendered with.

    Written once, on the GL thread, right after sg_setup() has asked the driver what
    the formats this adapter already names can do; read by the pass and the pipeline
    descriptions that follow it on the same thread. A file-scope atomic rather than a
    member because the pinned sokol_gfx has ONE device per process: two adapters
    cannot exist, so two copies of this number could only disagree.
*/
inline std::atomic<int> sceneSampleCount { sceneMsaaSamples };

//==============================================================================
//  The deck's shader programs, ported to the Sokol GL dialect.
//  These are TapeSceneShaders.h's vertex and fragment programs in sokol's
//  dialect rather than JUCE's. Three things change and nothing else does:
//    * desktop GL uses GLSL 330 core (the GLCORE backend's baseline), while
//      JUCE's Android/iOS ES context uses GLSL ES 300 with explicit precision.
//      Both spellings use `in`/`out` and a declared fragment output.
//    * TAPE_SCENE_HIGHP is already resolved: it is empty on desktop, which is
//      where this adapter runs (SokolBackend.h picks SOKOL_GLCORE), so the
//      qualifier is simply gone from the ported text.
//    * uNormalMatrix is a mat4 here and mat3 there. The SceneFrame carries a
//      full 4x4 inverse transpose because a native backend's shader multiplies
//      a float4 (see drawSceneFrameOpenGL's note), and mat3() of that takes the
//      same upper-left 3x3 the GL path extracts by hand.
//  The raw string literals are deliberate: the previous spellings of this port
//  used concatenated quoted lines, and one missing backslash silently put a
//  newline INSIDE a string literal - textually plausible, and a compile error
//  only in a SOKOL build.
//==============================================================================

constexpr const char vertexShaderSource[] = J37_SOKOL_SHADER_VERSION R"GLSL(

in vec4 aPosition;
in vec3 aNormal;

uniform mat4 uViewProjection;
uniform mat4 uModel;
uniform mat4 uNormalMatrix;
uniform float uMode;
uniform float uPackInner;
uniform float uPackOuter;
uniform float uTime;
uniform float uFlutter;

out vec3 vNormal;
out float vDetail;
out vec2 vLocal;

void main()
{
    vec3 p = aPosition.xyz;
    vDetail = length (aPosition.xy);
    vLocal = aPosition.xy;

    if (uMode > 0.5 && uMode < 1.5)
    {
        float radius = mix (uPackInner, uPackOuter, aPosition.z);
        p = vec3 (aPosition.xy * radius, aPosition.w);
        vDetail = radius;
    }
    else if (uMode > 1.5 && uMode < 2.5)
    {
        float t = aPosition.w;
        float envelope = t * (1.0 - t) * 4.0;
        p.z += sin (t * 11.0 - uTime * 6.0) * uFlutter * 0.030 * envelope;
        p.y += sin (t *  7.0 + uTime * 4.0) * uFlutter * 0.026 * envelope;
        vDetail = t * 40.0;
    }
    else if (uMode > 5.75 && uMode < 6.25)
    {
        // Only the glow material pulses; the panel remains stationary.
        p.z += sin (uTime * 2.6) * 0.004 * aPosition.w;
    }

    vNormal = mat3 (uNormalMatrix) * aNormal;
    gl_Position = uViewProjection * uModel * vec4 (p, 1.0);
}
)GLSL";

constexpr const char fragmentShaderSource[] = J37_SOKOL_SHADER_VERSION R"GLSL(

in vec3 vNormal;
in float vDetail;
in vec2 vLocal;

out vec4 fragColor;

uniform vec3 uBaseColour;
uniform vec3 uHighlightColour;
uniform vec3 uLightDirection;
uniform vec3 uTextureWeights;
uniform float uGlow;
uniform float uDrive;
uniform float uMode;
uniform float uTime;
uniform float uArcAngle;
uniform float uKeyDown;
uniform vec3 uPanelHalf;

//  Nothing in the build compiles the text above or below this line: it is a
//  string the driver parses when the first frame is drawn, so a mistake in it is
//  not a compiler error but a shader that fails to build, a pipeline that never
//  becomes valid and - before the logger above existed - an abort() with no
//  reason in it. The interpolation here had lost its closing paren and one of
//  its two factors, which is how the sokol renderer came to draw nothing at all
//  in either configuration.

// Subtle procedural surface texture for the control bank.
float hash (vec2 p)
{
    return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453123);
}

float valueNoise (vec2 p)
{
    vec2 i = floor (p);
    vec2 f = fract (p);
    vec2 u = f * f * (3.0 - 2.0 * f);

    return mix (mix (hash (i), hash (i + vec2 (1.0, 0.0)), u.x),
                mix (hash (i + vec2 (0.0, 1.0)), hash (i + vec2 (1.0, 1.0)), u.x), u.y);
}

// Procedural grain, tape shimmer and broad wear marks share local
// coordinates and user-controlled weights.
vec3 panelTexture (vec2 face)
{
    vec3 textureAccumulator = vec3 (0.0);

    textureAccumulator += vec3 ((hash (face * 7.5) - 0.5) * uTextureWeights.x);

    float tapeNoise = hash (face * 40.0
                            + vec2 (0.0, uTime * 6.0 * (1.0 + uGlow)));
    textureAccumulator += vec3 ((tapeNoise - 0.5) * uTextureWeights.y);

    float wearPattern = valueNoise (face * 4.0);
    textureAccumulator -= vec3 ((1.0 - wearPattern) * uTextureWeights.z);

    return textureAccumulator;
}

void main()
{
    // Normals and lighting are expressed in scene/view space. The vertex
    // stage applies the inverse-transpose normal matrix for the model.
    vec3 n = normalize (vNormal);
    vec3 l = normalize (uLightDirection);
    vec3 eye = vec3 (0.0, 0.0, 1.0);
    vec3 h = normalize (l + eye);

    float diffuse = max (dot (n, l), 0.0);
    float specular = pow (max (dot (n, h), 0.0), 38.0);
    float rim = pow (1.0 - max (dot (n, eye), 0.0), 3.0);

    vec3 colour = uBaseColour * (0.20 + 0.90 * diffuse);
    colour += uHighlightColour * specular * 0.70;
    colour += uHighlightColour * rim * (0.10 + 0.50 * uGlow);
    // Keep display output in the valid linear range even under bright
    // highlight combinations and low-precision mobile fragment hardware.
    colour = clamp (colour, vec3 (0.0), vec3 (1.0));

    if (uMode < 0.5)
    {
        // The transport: the accent tint that follows DRIVE, then the detail
        // bands, which cost a fract and save every texture.
        colour = mix (colour, uHighlightColour, 0.20 * uDrive) * (1.0 + 0.30 * uDrive);

        float band = 0.88
                     + 0.12 * smoothstep (0.18, 0.50, abs (fract (vDetail) - 0.5));
        fragColor = vec4 (colour * band, 1.0);
        return;
    }

    if (abs (uMode - 1.0) < 0.25)
    {
        float band = 0.88
                     + 0.12 * smoothstep (0.18, 0.50, abs (fract (vDetail) - 0.5));
        fragColor = vec4 (colour * band, 1.0);
        return;
    }

    if (abs (uMode - 2.0) < 0.25)
    {
        // Ribbon geometry already flutters in the vertex shader; retain its
        // along-tape detail without applying the control-panel texture.
        float ribbonBand = 0.88
                           + 0.12 * smoothstep (0.18, 0.50, abs (fract (vDetail) - 0.5));
        fragColor = vec4 (colour * ribbonBand, 1.0);
        return;
    }

    if (abs (uMode - 3.0) < 0.25)
    {
        vec2 panelHalf = max (abs (uPanelHalf.xy), vec2 (0.0001));
        vec2 uv = vLocal / panelHalf;
        colour += panelTexture (vLocal);
        colour *= 1.0 - 0.28 * smoothstep (0.35, 1.15, length (uv));
        fragColor = vec4 (colour, 1.0);
        return;
    }

    if (uMode < 4.5)
    {
        // A knob. The same two lights as everything else, plus a sheen that
        // tracks the index mark - so the highlight walks round the knurl as
        // the knob turns, which is how a knob reads as turning even when the
        // mark is a few pixels long.
        float sheen = pow (max (dot (n, h), 0.0), 9.0);
        colour += uHighlightColour * sheen * 0.16;
        colour *= 1.0 - 0.10 * max (0.0, -n.z);

        // The lit arc uses the knob mesh's local xy coordinates.
        float r = length (vLocal);
        float angle = atan (vLocal.x, vLocal.y);
        // Fade radial edges and bound the angular sweep to its lit segment.
        float t = clamp ((angle - uArcAngle) / 0.30, 0.0, 1.0);
        float arc = smoothstep (0.70, 0.80, r) * (1.0 - smoothstep (0.90, 0.99, r));
        colour += uHighlightColour * arc * (1.0 - t) * (0.35 + 0.65 * uGlow);

        fragColor = vec4 (colour, 1.0);
        return;
    }

    if (uMode < 5.5)
    {
        // A keycap darkens slightly while pressed.
        colour *= 1.0 - 0.35 * uKeyDown;
        fragColor = vec4 (colour, 1.0);
        return;
    }

    if (abs (uMode - 6.0) < 0.25)
    {
        // Explicit glow material: this is the only branch with variable alpha.
        fragColor = vec4 (uHighlightColour * uGlow, uGlow);
        return;
    }

    // Solid and any future unhandled material values remain opaque.
    fragColor = vec4 (colour, 1.0);
}
)GLSL";

//==============================================================================
//  The uniform blocks, tightly packed.
//  SG_UNIFORMLAYOUT_NATIVE is sokol's GL packing rule: members sit back to back
//  with no padding, in declaration order, and the desc's glsl_uniforms[] names
//  map each one to the GL uniform of the same name. The static_asserts below
//  pin the sizes the validation layer recomputes (VALIDATE_SHADERDESC_UNIFORMBLOCK
//  _SIZE_MISMATCH), so a reordered member fails the build rather than the frame.
//==============================================================================

// The two uniform blocks and the draw-to-block mapping live in SceneUniforms.h,
// with the cache that decides which of them still has to be uploaded. They are
// there rather than here because none of it needs sokol, a device or JUCE - and
// a mapping that cannot be compiled without a GPU is a mapping nobody tests.
static_assert (sizeof (SceneVertex) == 28, "SceneVertex is the 4+3 float layout the pipeline declares");

/**
    sokol_gfx adapter.

    THE SURFACE IS JUCE'S. An OpenGLContext is attached to the scene component
    and this object is its renderer, so the frame is recorded inside JUCE's own
    `renderOpenGL()` callback and JUCE swaps the buffers afterwards. That is the
    one difference from the other adapters and it is not a choice: JUCE does not
    expose "make the context current" on the message thread, so there is no way
    to submit a sokol frame from outside its callback. drawScene() therefore
    COPIES the frame under a mutex and requests a repaint; renderOpenGL() takes
    the copy and records it where the context is guaranteed to be current.

    WHAT IT DRAWS. The complete TapeScene frame - the same SceneFrame the
    OpenGL path draws, so the deck's arithmetic lives in one place
    (TapeSceneFrame.cpp) and this file is only its sokol spelling: shader,
    buffers, pipelines and per-draw uniforms.

    THREADING. drawScene/clear/beginFrame/endFrame arrive on the message
    thread; renderOpenGL runs on JUCE's GL thread. The one frame in flight
    crosses as a copied SceneFrame under a mutex - meshes are a shared immutable
    vector, so the copy is the draws list and a shared_ptr, not the geometry.

    DEVICE SCOPE. This pinned sokol_gfx version has one process-global device,
    not one device per JUCE context. A lease prevents two plugin editors from
    reinitialising that global state against independent GL contexts; an editor
    that cannot acquire it keeps the existing software scene.

    RESOURCE LIFETIME. Everything GL/sokol-owned is created and destroyed with
    the context: newOpenGLContextCreated() sets the device up, and
    openGLContextClosing() discards every handle before sg_shutdown() - which
    must run WHILE the context is still current, so shutdown() detaches first
    and clears the renderer afterwards.
*/
class SokolRenderer final : public NativeRenderer,
                            private juce::OpenGLRenderer
{
public:
    bool initialise (juce::Component& component, Config config) override
    {
        shutdown();

        if (! acquireSokolContextLease())
            return fail (
                "sokol_gfx: only one active GL context is supported; using the software renderer");
        width = juce::jmax (1, config.width);
        height = juce::jmax (1, config.height);

        context = std::make_unique<juce::OpenGLContext>();
        context->setComponentPaintingEnabled (false);
        context->setContinuousRepainting (false);
        // Display-locked, from the adapter's config: 1 is v-sync, which is also
        // the interval adaptive sync paces around, and never 2+ (a multiple of
        // the refresh defeats the variable-refresh range).
        context->setSwapInterval (juce::jlimit (0, 4, config.vsyncInterval));
#if defined (SOKOL_GLES3)
        context->setPreferredVersion ({ 3, 0 });
#else
        context->setPreferredVersion ({ 3, 3 });
        context->setPreferredProfile (juce::OpenGLProfile::core);
#endif

        // Keep the requested surface format paired with the Sokol pipeline
        // format. GLES platforms expose a depth buffer without stencil.
        juce::OpenGLPixelFormat pixelFormat;
        pixelFormat.depthBufferBits = 24;
#if ! defined (SOKOL_GLES3)
        pixelFormat.stencilBufferBits = 8;
#endif
        context->setPixelFormat (pixelFormat);

        context->setRenderer (this);
        deviceSetupFailed.store (false, std::memory_order_relaxed);
        context->attachTo (component);

        if (! context->isAttached())
        {
            shutdown();
            return fail ("sokol_gfx: JUCE could not attach an OpenGL context");
        }

        {
            const std::lock_guard<std::mutex> lock (frameMutex);
            pendingFrame = SceneFrame {};
            hasPendingFrame = false;
            drawFailure.clear();
        }

        // The device itself is created in newOpenGLContextCreated(), where the
        // context is current by construction. This flag is what tells the caller
        // whether that has happened yet.
        initialised = true;
        failure.clear();
        return true;
    }

    bool drawScene (const SceneFrame& frame) override
    {
        // NativeFrameSubmission validates this snapshot before dispatch. Avoid
        // walking the shared mesh topology a second time on every timer tick.
        if (! deviceReady.load (std::memory_order_acquire))
            return false;

        // A copy, because the caller's frame dies at the end of its scope and
        // this lands on the GL thread some time later. The meshes are a shared
        // immutable vector, so topology is not duplicated - only the draws.
        {
            const std::lock_guard<std::mutex> lock (frameMutex);
            pendingFrame = frame;
            hasPendingFrame = true;
            drawFailure.clear();
        }

        return true;
    }

    void resize (Config config) override
    {
        // A default-pass render uses the size it is handed, so there is nothing
        // to reallocate here - which is the whole of why sokol_gfx is the cheap
        // adapter to keep correct through a host resize.
        {
            const std::lock_guard<std::mutex> lock (frameMutex);
            width = juce::jmax (1, config.width);
            height = juce::jmax (1, config.height);
        }

        if (context != nullptr)
            context->triggerRepaint();
    }

    bool isPresentable() const noexcept override
    {
        return initialised && context != nullptr && context->isAttached()
            && deviceReady.load (std::memory_order_acquire);
    }

    bool hasFatalFailure() const noexcept override
    {
        return initialised && context != nullptr && context->isAttached()
            && ! deviceReady.load (std::memory_order_acquire)
            && deviceSetupFailed.load (std::memory_order_acquire);
    }

    void shutdown() noexcept override
    {
        if (context != nullptr)
        {
            // Detach FIRST: JUCE calls openGLContextClosing() on the GL thread
            // during the detach, which is the only place sg_shutdown() can run
            // with a current context. Clearing the renderer first would skip
            // that callback and leave sokol set up over a dead context.
            context->detach();
            context->setRenderer (nullptr);
            context.reset();
        }

        deviceReady.store (false, std::memory_order_release);
        deviceSetupFailed.store (false, std::memory_order_relaxed);
        releaseSokolContextLease();
        initialised = false;
    }

    bool beginFrame() override { return isPresentable(); }

    void clear (juce::Colour) override
    {
        // The submitted SceneFrame carries the clear colour for its pass.
    }

    void endFrame() override
    {
        if (isPresentable())
            context->triggerRepaint();
    }

    bool isInitialised() const noexcept override { return initialised; }

    juce::String status() const override
    {
        if (! initialised)
            return failure;

        if (! deviceReady.load (std::memory_order_acquire))
        {
            if (deviceSetupFailed.load (std::memory_order_acquire))
                return "sokol_gfx: device setup failed or the active GL backend is unsupported";

            return "sokol_gfx: the GL context has not produced a frame yet";
        }

        const std::lock_guard<std::mutex> lock (frameMutex);
        if (drawFailure.isNotEmpty())
            return drawFailure;

        return juce::String ("sokol_gfx on ") + backendName() + ", "
             + juce::String (sceneSampleCount.load (std::memory_order_relaxed)) + "x MSAA";
    }

private:
    //==========================================================================
    //  juce::OpenGLRenderer
    //==========================================================================

    void newOpenGLContextCreated() override
    {
        deviceReady.store (false, std::memory_order_relaxed);
        deviceSetupFailed.store (false, std::memory_order_relaxed);

        if (! acquireSokolContextLease())
        {
            deviceSetupFailed.store (true, std::memory_order_release);
            return;
        }

        sg_desc desc {};
        desc.environment.defaults.color_format = SG_PIXELFORMAT_RGBA8;
        desc.environment.defaults.depth_format = sceneDepthFormat;
        desc.environment.defaults.sample_count = sceneMsaaSamples;

        //  Sokol has NO logger unless this is installed, and it is silent without
        //  one - "sokol-gfx will be completely silent, e.g. it will not report
        //  errors, warnings and validation layer messages", in its own words.
        //  That is what made a Debug abort unreadable: the validation layer found
        //  a bad sg_pipeline_desc, called _SG_PANIC and the CRT put up "abort()
        //  has been called" - a dialog with no reason in it, because the reason
        //  is a string handed to this callback and there was no callback. So one
        //  is installed in EVERY build, not only under SOKOL_VALIDATE (which is
        //  only ever defined by SokolBackend.h for a diagnostic configure): the
        //  messages are cheap, they only happen on failure, and a renderer that
        //  dies silently is a renderer nobody can fix.
        desc.logger.func = sokolLog;
        desc.logger.user_data = this;

        sg_setup (&desc);
        if (! sg_isvalid())
        {
            deviceSetupFailed.store (true, std::memory_order_release);
            return;
        }

#if defined (SOKOL_GLES3)
        if (sg_query_backend() != SG_BACKEND_GLES3)
#else
        if (sg_query_backend() != SG_BACKEND_GLCORE)
#endif
        {
            // The context is current here, so release the device Sokol just set
            // up before returning from an unsupported backend.
            sg_shutdown();
            deviceSetupFailed.store (true, std::memory_order_release);
            return;
        }

        //  WHAT THIS DEVICE CAN ACTUALLY RENDER. The pass and the pipelines used to
        //  ask for 4x MSAA unconditionally, and a driver that cannot multisample the
        //  scene's depth format answers that with a validation abort rather than a
        //  picture - the render thread dies and the panel falls back to the CPU paint
        //  path with no reason recorded anywhere. sg_query_pixelformat() is the
        //  library's own answer about the two formats this adapter already names, so
        //  the request is clamped to what the device reports instead of hoped for.
        const auto colourInfo = sg_query_pixelformat (SG_PIXELFORMAT_RGBA8);
        const auto depthInfo = sg_query_pixelformat (sceneDepthFormat);

        if (! colourInfo.render || ! depthInfo.render || ! depthInfo.depth)
        {
            sg_shutdown();
            deviceSetupFailed.store (true, std::memory_order_release);
            const std::lock_guard<std::mutex> lock (frameMutex);
            drawFailure =
                "sokol_gfx: the device cannot render the scene's colour and depth formats";
            return;
        }

        sceneSampleCount.store (colourInfo.msaa && depthInfo.msaa ? sceneMsaaSamples : 1,
                                std::memory_order_relaxed);

        //  What this device can do goes into the trace first, then the hooks that
        //  make the per-frame numbers exist. Both are no-ops without the switch.
        sokolTrace::reportCapabilities (backendName());
        sokolTrace::install();

        // Every handle below belonged to the previous context. GL objects die
        // with it, so the cached ids must not outlive them.
        shader = {};
        mainPipeline = {};
        glowPipeline = {};
        appliedPipeline = {};
        gpuMeshes.clear();
        uploadedFrom = nullptr;
        {
            const std::lock_guard<std::mutex> lock (frameMutex);
            drawFailure.clear();
        }
        deviceReady.store (true, std::memory_order_release);
    }

    void renderOpenGL() override
    {
        if (! deviceReady.load (std::memory_order_acquire) || ! sg_isvalid())
            return;

        int logicalWidth = 1;
        int logicalHeight = 1;
        SceneFrame frame;
        {
            const std::lock_guard<std::mutex> lock (frameMutex);
            logicalWidth = width;
            logicalHeight = height;

            if (! hasPendingFrame)
                    return;

            frame = std::move (pendingFrame);
            pendingFrame = SceneFrame {};
            hasPendingFrame = false;
        }
        const auto renderingScale = context->getRenderingScale();
        const auto framebufferWidth = juce::jmax (
            1, static_cast<int> (std::lround (static_cast<double> (logicalWidth) * renderingScale)));
        const auto framebufferHeight = juce::jmax (
            1, static_cast<int> (std::lround (static_cast<double> (logicalHeight) * renderingScale)));

        // GPU resources are created here, never on the message thread: this is
        // the only callback where the context is current by construction.
        if (! (ensureShader() && ensurePipelines() && ensureMeshes (frame)))
        {
            // An asynchronous setup failure: tear Sokol down while the context is
            // still current so openGLContextClosing() does not leave the device
            // initialized, then drop out of the presentable set and let the
            // editor restore the CPU paint path. drawFailure keeps the reason.
            if (sg_isvalid())
                sg_shutdown();

            sokolTrace::reset();

            deviceReady.store (false, std::memory_order_release);
            deviceSetupFailed.store (true, std::memory_order_release);

            // Keep the last presented frame rather than replacing it with an
            // empty clear. The reason is written under the same mutex drawScene()
            // and status() use, so the panel reads either the failure or a later
            // success - never a torn string.
            const std::lock_guard<std::mutex> lock (frameMutex);
            if (drawFailure.isEmpty())
                drawFailure = "sokol_gfx: the scene frame could not be drawn";
            return;
        }

        sg_pass_action action {};
        action.colors[0].load_action = SG_LOADACTION_CLEAR;
        action.colors[0].clear_value = { frame.backgroundColour[0],
                                         frame.backgroundColour[1],
                                         frame.backgroundColour[2],
                                         frame.backgroundColour[3] };
        action.depth.load_action = SG_LOADACTION_CLEAR;
        action.depth.clear_value = 1.0f;

        // sokol_gfx has no windowing layer of its own: JUCE owns the surface.
        // Its framebuffer is not zero on iOS, and render scale converts logical
        // component dimensions to physical pixels on high-DPI displays.
        sg_swapchain swapchain {};
        swapchain.width = framebufferWidth;
        swapchain.height = framebufferHeight;
        swapchain.sample_count = sceneSampleCount.load (std::memory_order_relaxed);
        swapchain.color_format = SG_PIXELFORMAT_RGBA8;
        swapchain.depth_format = sceneDepthFormat;
        swapchain.gl.framebuffer = context->getFrameBufferID();

        sg_pass pass {};
        pass.action = action;
        pass.swapchain = swapchain;

#if defined (SOKOL_DEBUG)
        sg_push_debug_group ("tape_scene_frame");
#endif

        sg_begin_pass (&pass);

        //  A pass starts with no pipeline applied, which is also what sokol
        //  records: sg_apply_pipeline is what resets the "bindings and uniforms
        //  applied since the pipeline" counter, and a pass that begins with a
        //  stale one would let a draw through without them. See drawFrame().
        appliedPipeline = {};

        drawFrame (frame);
#if defined (SOKOL_DEBUG)
        sg_pop_debug_group ();
#endif

        sg_end_pass();
        sg_commit();
    }

    void openGLContextClosing() override
    {
        releaseSceneResources();

        if (deviceReady.exchange (false, std::memory_order_acq_rel) && sg_isvalid())
            sg_shutdown();

        //  The hooks were installed on the device that has just gone: the next
        //  context installs its own, and the statistics start again from zero.
        sokolTrace::reset();

        releaseSokolContextLease();
    }

    //==========================================================================
    //  Scene resources
    //==========================================================================

    /** The shader: both deck programs plus the uniform-block descriptions the
        GL backend maps onto them. One creation per context. */
    bool ensureShader()
    {
        if (shader.id != 0)
            return true;

        sg_shader_desc desc {};
        desc.vertex_func.source = vertexShaderSource;
        desc.fragment_func.source = fragmentShaderSource;

        desc.attrs[0].base_type = SG_SHADERATTRBASETYPE_FLOAT;
        desc.attrs[0].glsl_name = "aPosition";
        desc.attrs[1].base_type = SG_SHADERATTRBASETYPE_FLOAT;
        desc.attrs[1].glsl_name = "aNormal";

        auto& vsBlock = desc.uniform_blocks[0];
        vsBlock.stage = SG_SHADERSTAGE_VERTEX;
        vsBlock.size = sizeof (VsUniforms);
        vsBlock.layout = SG_UNIFORMLAYOUT_NATIVE;
        vsBlock.glsl_uniforms[0] = { SG_UNIFORMTYPE_MAT4, 1, "uViewProjection" };
        vsBlock.glsl_uniforms[1] = { SG_UNIFORMTYPE_MAT4, 1, "uModel" };
        vsBlock.glsl_uniforms[2] = { SG_UNIFORMTYPE_MAT4, 1, "uNormalMatrix" };
        vsBlock.glsl_uniforms[3] = { SG_UNIFORMTYPE_FLOAT, 1, "uMode" };
        vsBlock.glsl_uniforms[4] = { SG_UNIFORMTYPE_FLOAT, 1, "uPackInner" };
        vsBlock.glsl_uniforms[5] = { SG_UNIFORMTYPE_FLOAT, 1, "uPackOuter" };
        vsBlock.glsl_uniforms[6] = { SG_UNIFORMTYPE_FLOAT, 1, "uTime" };
        vsBlock.glsl_uniforms[7] = { SG_UNIFORMTYPE_FLOAT, 1, "uFlutter" };

        auto& fsBlock = desc.uniform_blocks[1];
        fsBlock.stage = SG_SHADERSTAGE_FRAGMENT;
        fsBlock.size = sizeof (FsUniforms);
        fsBlock.layout = SG_UNIFORMLAYOUT_NATIVE;
        fsBlock.glsl_uniforms[0] = { SG_UNIFORMTYPE_FLOAT3, 1, "uBaseColour" };
        fsBlock.glsl_uniforms[1] = { SG_UNIFORMTYPE_FLOAT3, 1, "uHighlightColour" };
        fsBlock.glsl_uniforms[2] = { SG_UNIFORMTYPE_FLOAT3, 1, "uLightDirection" };
        fsBlock.glsl_uniforms[3] = { SG_UNIFORMTYPE_FLOAT3, 1, "uTextureWeights" };
        fsBlock.glsl_uniforms[4] = { SG_UNIFORMTYPE_FLOAT3, 1, "uPanelHalf" };
        fsBlock.glsl_uniforms[5] = { SG_UNIFORMTYPE_FLOAT, 1, "uGlow" };
        fsBlock.glsl_uniforms[6] = { SG_UNIFORMTYPE_FLOAT, 1, "uDrive" };
        fsBlock.glsl_uniforms[7] = { SG_UNIFORMTYPE_FLOAT, 1, "uMode" };
        fsBlock.glsl_uniforms[8] = { SG_UNIFORMTYPE_FLOAT, 1, "uTime" };
        fsBlock.glsl_uniforms[9] = { SG_UNIFORMTYPE_FLOAT, 1, "uArcAngle" };
        fsBlock.glsl_uniforms[10] = { SG_UNIFORMTYPE_FLOAT, 1, "uKeyDown" };

        shader = sg_make_shader (&desc);

        // A freshly created program holds zeroed uniforms, whatever the cache
        // remembers of the program it replaces.
        uniformCache.reset();

        if (shader.id == 0)
        {
            const std::lock_guard<std::mutex> lock (frameMutex);
            drawFailure = "sokol_gfx: the deck's shader could not be compiled";
            return false;
        }

        return true;
    }

    /** Two pipelines off the one shader: the scene's own depth-tested pass, and
        the additive-blend variant the glow disc draw with - the same split the
        OpenGL path makes with glEnable(GL_BLEND)/glBlendFunc(SRC_ALPHA, ONE). */
    bool ensurePipelines()
    {
        if (mainPipeline.id != 0 && glowPipeline.id != 0)
            return true;

        if (mainPipeline.id != 0)
        {
            sg_destroy_pipeline (mainPipeline);
            mainPipeline = {};
        }

        if (glowPipeline.id != 0)
        {
            sg_destroy_pipeline (glowPipeline);
            glowPipeline = {};
        }

        if (! ensureShader())
            return false;

        sg_pipeline_desc desc {};
        desc.shader = shader;
        desc.layout.buffers[0].stride = static_cast<int> (sizeof (SceneVertex));
        desc.layout.attrs[0].format = SG_VERTEXFORMAT_FLOAT4;   // aPosition
        desc.layout.attrs[0].offset = 0;
        desc.layout.attrs[0].buffer_index = 0;
        desc.layout.attrs[1].format = SG_VERTEXFORMAT_FLOAT3;   // aNormal
        desc.layout.attrs[1].offset = 16;
        desc.layout.attrs[1].buffer_index = 0;
        desc.index_type = SG_INDEXTYPE_UINT32;
        desc.color_count = 1;
        desc.colors[0].pixel_format = SG_PIXELFORMAT_RGBA8;
        desc.depth.pixel_format = sceneDepthFormat;
        desc.depth.compare = SG_COMPAREFUNC_LESS_EQUAL;
        desc.depth.write_enabled = true;
        desc.cull_mode = SG_CULLMODE_NONE;
        desc.sample_count = sceneSampleCount.load (std::memory_order_relaxed);

#if defined (SOKOL_DEBUG)
        desc.label = "tape_scene_main";
        desc.colors[0].label = "main_color_target";
        desc.depth.label = "depth_stencil";
#endif

        mainPipeline = sg_make_pipeline (&desc);

        desc.colors[0].blend.enabled = true;
        desc.colors[0].blend.src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA;
        desc.colors[0].blend.dst_factor_rgb = SG_BLENDFACTOR_ONE;
        desc.colors[0].blend.src_factor_alpha = SG_BLENDFACTOR_ONE;
        desc.colors[0].blend.dst_factor_alpha = SG_BLENDFACTOR_ONE;

        glowPipeline = sg_make_pipeline (&desc);

        if (mainPipeline.id == 0 || glowPipeline.id == 0)
        {
            if (mainPipeline.id != 0)
            {
                sg_destroy_pipeline (mainPipeline);
                mainPipeline = {};
            }

            if (glowPipeline.id != 0)
            {
                sg_destroy_pipeline (glowPipeline);
                glowPipeline = {};
            }

            const std::lock_guard<std::mutex> lock (frameMutex);
            drawFailure = "sokol_gfx: the scene pipelines could not be created";
            return false;
        }

        return true;
    }

    /** Uploads the frame's shared topology once. Keyed on the identity of the
        frame's meshes vector - sharedSceneMeshes() is a function-local static,
        so the same address means byte-identical geometry. */
    bool ensureMeshes (const SceneFrame& frame)
    {
        if (! frame.meshes)
            return false;

        if (uploadedFrom == frame.meshes.get() && ! gpuMeshes.empty())
            return true;

        releaseMeshes();

        gpuMeshes.reserve (frame.meshes->size());

        for (const auto& geometry : *frame.meshes)
        {
            GpuMesh mesh;

            if (geometry.indices.empty() || geometry.vertices.empty())
            {
                releaseMeshes();
                const std::lock_guard<std::mutex> lock (frameMutex);
                drawFailure = "sokol_gfx: scene mesh has no vertex or index data";
                return false;
            }

            if (geometry.indices.size() > static_cast<std::size_t> (
                                              std::numeric_limits<int>::max())
                || geometry.vertices.size() > std::numeric_limits<std::size_t>::max()
                                                   / sizeof (SceneVertex)
                || geometry.indices.size() > std::numeric_limits<std::size_t>::max()
                                                  / sizeof (std::uint32_t))
            {
                releaseMeshes();
                const std::lock_guard<std::mutex> lock (frameMutex);
                drawFailure = "sokol_gfx: scene mesh exceeds the supported buffer size";
                return false;
            }

            sg_buffer_desc vertices {};
            vertices.size = geometry.vertices.size() * sizeof (SceneVertex);
            vertices.data.ptr = geometry.vertices.data();
            vertices.data.size = vertices.size;
            vertices.usage.vertex_buffer = true;
            mesh.vertices = sg_make_buffer (&vertices);

            sg_buffer_desc indices {};
            indices.size = geometry.indices.size() * sizeof (std::uint32_t);
            indices.data.ptr = geometry.indices.data();
            indices.data.size = indices.size;
            indices.usage.vertex_buffer = false;
            indices.usage.index_buffer = true;
            mesh.indices = sg_make_buffer (&indices);

            mesh.indexCount = static_cast<int> (geometry.indices.size());

            if (mesh.vertices.id == 0 || mesh.indices.id == 0)
            {
                if (mesh.vertices.id != 0)
                    sg_destroy_buffer (mesh.vertices);
                if (mesh.indices.id != 0)
                    sg_destroy_buffer (mesh.indices);

                releaseMeshes();
                const std::lock_guard<std::mutex> lock (frameMutex);
                drawFailure = "sokol_gfx: mesh buffer allocation failed";
                return false;
            }

            gpuMeshes.push_back (mesh);
        }

        uploadedFrom = frame.meshes.get();
        return true;
    }

    /** Records every draw of a validated frame. Called inside the frame's
        pass; the bindings are re-applied per draw because the mesh is. The two
        uniform blocks go through the cache, so a draw that repeats the block
        the program already holds - the fragment block of two knobs with the
        same angle, the vertex block of a frame that did not move - costs no
        upload at all.

        THE PIPELINE IS APPLIED ONLY WHEN IT CHANGES, and that is sokol's rule
        rather than an optimisation. sg_apply_pipeline resets the library's
        "what has been applied since this pipeline" counter to zero and every
        uniform block has to be re-applied after it; the cache exists precisely
        to NOT re-upload a block that is already in the program, so re-applying
        the pipeline per draw while the cache skips the upload fails sokol's own
        check (VALIDATE_DRAW_REQUIRED_BINDINGS_OR_UNIFORMS_MISSING) and, in a
        Debug build, aborts the render thread on the first frame. Applying the
        pipeline on a change - and dropping the cache with it, because the new
        program has uploaded nothing - keeps both properties true: one upload
        per block per program, and every block present when the draw is made. */
    void drawFrame (const SceneFrame& frame) noexcept
    {
        for (const auto& draw : frame.draws)
        {
            if (draw.meshIndex >= gpuMeshes.size())
                continue;

            const auto& mesh = gpuMeshes[draw.meshIndex];
            if (mesh.vertices.id == 0 || mesh.indices.id == 0 || mesh.indexCount <= 0)
                continue;

            const auto uniforms = makeDrawUniforms (frame, draw);
            const auto& vs = uniforms.vertex;
            const auto& fs = uniforms.fragment;

            const auto pipeline = draw.material == SceneMaterial::glow ? glowPipeline
                                                                       : mainPipeline;

            if (pipeline.id != appliedPipeline.id)
            {
                sg_apply_pipeline (pipeline);
                appliedPipeline = pipeline;

                // A different program holds none of this renderer's blocks yet.
                uniformCache.invalidate();
            }

            sg_bindings bindings {};
            bindings.vertex_buffers[0] = mesh.vertices;
            bindings.index_buffer = mesh.indices;
            sg_apply_bindings (&bindings);

            if (uniformCache.take (vs))
            {
                const sg_range vsRange { &vs, sizeof (vs) };
                sg_apply_uniforms (0, &vsRange);
            }

            if (uniformCache.take (fs))
            {
                const sg_range fsRange { &fs, sizeof (fs) };
                sg_apply_uniforms (1, &fsRange);
            }

            sg_draw (0, mesh.indexCount, 1);
        }
    }

    /** The scene's lever on the cache. A palette or a control bank can move
        without changing a byte of the blocks it produces, and this is how the
        editor says so instead of hoping the comparison notices. */
    void invalidateUniforms() noexcept override { uniformCache.invalidate(); }

    void releaseMeshes() noexcept
    {
        if (! sg_isvalid())
        {
            gpuMeshes.clear();
            uploadedFrom = nullptr;
            return;
        }

        for (auto& mesh : gpuMeshes)
        {
            if (mesh.vertices.id != 0)
                sg_destroy_buffer (mesh.vertices);
            if (mesh.indices.id != 0)
                sg_destroy_buffer (mesh.indices);
        }

        gpuMeshes.clear();
        uploadedFrom = nullptr;
    }

    void releaseSokolContextLease() noexcept
    {
        if (ownsSokolContextLease.exchange (false, std::memory_order_acq_rel))
            sokolContextClaimed.store (false, std::memory_order_release);
    }

    bool acquireSokolContextLease() noexcept
    {
        if (ownsSokolContextLease.load (std::memory_order_acquire))
            return true;

        bool expected = false;
        if (! sokolContextClaimed.compare_exchange_strong (
                expected, true, std::memory_order_acq_rel, std::memory_order_acquire))
            return false;

        ownsSokolContextLease.store (true, std::memory_order_release);
        return true;
    }

    /** Discards everything GL-owned. Runs from openGLContextClosing(), with
        the context current, and from nowhere else: the handles are dead the
        moment the context is gone, so destroying them later would be GL calls
        against another surface. */
    void releaseSceneResources() noexcept
    {
        // Nothing is applied once the context has gone, and the next context's
        // first draw must apply its own pipeline rather than assume this one.
        appliedPipeline = {};

        if (sg_isvalid())
        {
            releaseMeshes();

            if (shader.id != 0)
            {
                sg_destroy_shader (shader);
                shader = {};
            }

            if (mainPipeline.id != 0)
            {
                sg_destroy_pipeline (mainPipeline);
                mainPipeline = {};
            }

            if (glowPipeline.id != 0)
            {
                sg_destroy_pipeline (glowPipeline);
                glowPipeline = {};
            }
        }
        else
        {
            gpuMeshes.clear();
            uploadedFrom = nullptr;
            shader = {};
            mainPipeline = {};
            glowPipeline = {};
            appliedPipeline = {};
        }
    }

    static const char* backendName() noexcept
    {
        switch (sg_query_backend())
        {
            case SG_BACKEND_GLCORE:   return "OpenGL core";
            case SG_BACKEND_GLES3:    return "OpenGL ES 3";
            case SG_BACKEND_METAL_IOS:
            case SG_BACKEND_METAL_MACOS:
            case SG_BACKEND_METAL_SIMULATOR: return "Metal";
            case SG_BACKEND_D3D11:    return "Direct3D 11";
            case SG_BACKEND_WGPU:     return "WebGPU";
            case SG_BACKEND_VULKAN:   return "Vulkan";
            case SG_BACKEND_DUMMY:    return "Dummy";
            default:                  return "an unknown backend";
        }
    }

    bool fail (juce::String reason)
    {
        failure = std::move (reason);
        return false;
    }

    struct GpuMesh
    {
        sg_buffer vertices {};
        sg_buffer indices {};
        int indexCount = 0;
    };

    std::unique_ptr<juce::OpenGLContext> context;
    juce::String failure;
    int width = 1;
    int height = 1;
    std::atomic<bool> deviceReady { false };
    std::atomic<bool> deviceSetupFailed { false };
    std::atomic<bool> ownsSokolContextLease { false };
    bool initialised = false;

    // The frame crossing from the message thread to the GL thread.
    mutable std::mutex frameMutex;
    SceneFrame pendingFrame;
    bool hasPendingFrame = false;
    juce::String drawFailure;

    /** Which of the two stage blocks the program is holding, and the generation
        the scene last marked. The bytes belong to the recording thread like the
        resources below; the generation is the one field the message thread
        writes, which is why it is atomic. */
    UniformCache uniformCache;

    // GL-thread-only scene resources.
    sg_shader shader {};
    sg_pipeline mainPipeline {};
    sg_pipeline glowPipeline {};
    /** The pipeline sokol currently has applied inside the live pass - the one
        field that keeps a draw from re-applying it (see drawFrame). */
    sg_pipeline appliedPipeline {};
    std::vector<GpuMesh> gpuMeshes;
    const void* uploadedFrom = nullptr;
};
} // namespace

//==============================================================================
//  Factory
//==============================================================================

std::unique_ptr<NativeRenderer> createSokolRenderer()
{
    return std::make_unique<SokolRenderer>();
}
} // namespace j37::render
#else
namespace j37::render
{
std::unique_ptr<NativeRenderer> createSokolRenderer() { return {}; }
}
#endif