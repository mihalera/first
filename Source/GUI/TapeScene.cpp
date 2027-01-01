/*
  ==============================================================================
    TapeScene - the deck's transport, rendered as geometry and lit on the GPU.
  ==============================================================================
*/

#include "TapeScene.h"

// The shutdown report asks for the GL thread by id; this is the thread that has
// it, so it is named here the first time a frame is drawn - that is what tells
// "the scene never started" apart from "the scene started and then stalled".
#include "Diagnostics/DiagCore.h"

#include "RenderBackend.h"
#include "GUI/Hardware3DLayout.h"
#include "GUI/PanelAssets.h"
#include "GUI/PanelPaint.h"
#include "SceneLayout.h"
#include "SceneModelFormat.h"
#include "SceneModelLoader.h"
#include "SceneModelSlots.h"
#include "SceneSoftwareRenderer.h"
#include "TapeSceneShaders.h"
#include "SceneFrame.h"
#include "NativeRenderer_Sokol.h"
#include <BinaryData.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <limits>

// JUCE 9 keeps every GL command and every GL enum in juce::gl. Keep the using
// directive in this implementation file rather than exposing GL names in the header.
using namespace juce::gl;

// The deck's shader sources, which were the middle of this file's
// scene namespace until they moved to a header of their own.
using j37scene::fragmentShaderSource;
using j37scene::vertexShaderSource;

namespace {
//==========================================================================
//  The scene
//
//  Measured in the window's own units, not in pixels. The window is the deck's
//  top-right block - the strip resized() keeps clear of every control, which
//  is 64 x 60 whatever the panel is doing - and a scene sized in pixels would
//  be a different picture at every panel size. The camera below frames this
//  box instead, so the composition is the same at all of them.
//
//  It runs DIAGONALLY, because that is what a window a quarter as tall as it
//  is wide can hold without wasting the space: the supply reel high on the
//  left, the take-up low on the right, and the head low on the left with the
//  tape coming down onto its face, round its edge and away to the right. Put
//  the reels side by side instead and the box is half empty above and below.
//
//  Right-handed, +x right, +y up, +z toward the eye.
//
//  Every number this scene is made of lives in SceneLayout.h - the deck, the
//  bank's control table, the camera and the light - so the composition is one
//  file rather than a copy per reader. These builders, the frame builder in
//  TapeSceneFrame.cpp and tests/scene_frame all read that one copy.
//==========================================================================
using j37::render::scene::bankCentreZ;
using j37::render::scene::bankFaceZ;
using j37::render::scene::bankHalfDepth;
using j37::render::scene::bankHalfHeight;
using j37::render::scene::bankHalfWidth;
using j37::render::scene::bankKeyHalfX;
using j37::render::scene::bankKeyHalfY;
using j37::render::scene::bankKeyHalfZ;
using j37::render::scene::bankKnobCount;
using j37::render::scene::bankKnobFaceZ;
using j37::render::scene::bankKnobRadius;
using j37::render::scene::cameraFieldOfViewDegrees;
using j37::render::scene::cameraPitchRadians;
using j37::render::scene::cameraYawRadians;
using j37::render::scene::controlBankCount;
using j37::render::scene::controlPlacements;
using j37::render::scene::guideRollerHalfZ;
using j37::render::scene::guideRollerRadius;
using j37::render::scene::headHalfX;
using j37::render::scene::headHalfY;
using j37::render::scene::headHalfZ;
using j37::render::scene::knobArcMargin;
using j37::render::scene::knobMaximumAngle;
using j37::render::scene::knobMinimumAngle;
using j37::render::scene::lightX;
using j37::render::scene::lightY;
using j37::render::scene::lightZ;
using j37::render::scene::packEmptyFraction;
using j37::render::scene::packFullFraction;
using j37::render::scene::packHalfThickness;
using j37::render::scene::packInnerFraction;
using j37::render::scene::ribbonAnchorPositions;
using j37::render::scene::sceneHalfDepth;
using j37::render::scene::sceneHalfHeight;
using j37::render::scene::sceneHalfWidth;
using j37::render::scene::supplyCentreX;
using j37::render::scene::supplyCentreY;
using j37::render::scene::supplyRadius;
using j37::render::scene::takeUpCentreX;
using j37::render::scene::takeUpCentreY;
using j37::render::scene::takeUpRadius;
using j37::render::scene::tapeWidth;

// The anchors as points. SceneLayout.h keeps them as plain numbers so a
// harness with no maths library can include it; this is the one place in the
// scene that wants them as vectors.
const std::array<glm::vec3, ribbonAnchorPositions.size()> ribbonAnchors = [] {
    std::array<glm::vec3, ribbonAnchorPositions.size()> anchors{};
    for (std::size_t i = 0; i < anchors.size(); ++i)
        anchors[i] = {ribbonAnchorPositions[i][0], ribbonAnchorPositions[i][1],
                      ribbonAnchorPositions[i][2]};
    return anchors;
}();

//==========================================================================
//  Vertex layout, shared by every mesh: four floats of position - the
//  fourth being the payload the vertex shader branches on - and three of
//  normal, twenty-eight bytes in all.
//
//  The stride and the normal's offset are spelled where they are used, as
//  sizeof() and offsetof() on SceneVertex itself (see uploadMesh below). They
//  used to be named constants here as well, next to a second copy of the eight
//  mesh indices; nothing in this file read either set, because the draw calls
//  that use the indices live in TapeSceneFrame.cpp, which has its own. Clang's
//  -Wunused-const-variable is what noticed, and deleting them is the fix - a
//  value written twice is a value that can disagree with itself.
//==========================================================================

// A draw's material IS the shader's uMode: SceneMaterial numbers the same
// seven materials the GLSL branches on, and the fragment shader's ranges are
// bands (uMode < 0.5, < 3.5, < 4.5, < 5.5, else) chosen to hold them.

using SceneGeometry = j37::render::SceneMesh;

std::uint32_t slotTriangleBudget(const char* slotSymbol) noexcept {
    for (const auto& slot : j37::render::scene::modelSlots)
        if (std::strcmp(slot.symbol, slotSymbol) == 0)
            return slot.triangleBudget;
    return 0;
}

template <typename FallbackFn>
SceneGeometry loadSlotModelOrFallback(const char* slotSymbol, FallbackFn&& fallback) {
    const auto budget = slotTriangleBudget(slotSymbol);
    if (budget > 0) {
        if (const auto loaded = j37::render::loadEmbeddedModel(slotSymbol))
            if (loaded->indices.size() / 3u <= budget)
                return *loaded;
    }

    return fallback();
}

void addVertex(SceneGeometry& geometry,
               const glm::vec3& position,
               const glm::vec3& normal,
               float payload = 0.0f) {
    geometry.vertices.push_back({{position.x, position.y, position.z, payload},
                                 {normal.x, normal.y, normal.z}});
}

std::uint32_t addVertexReturningIndex(SceneGeometry& geometry,
                                      const glm::vec3& position,
                                      const glm::vec3& normal,
                                      float payload = 0.0f) {
    const auto index = static_cast<std::uint32_t>(geometry.vertices.size());
    addVertex(geometry, position, normal, payload);
    return index;
}

void addTriangle(std::vector<std::uint32_t>& indices,
                 std::uint32_t a,
                 std::uint32_t b,
                 std::uint32_t c) {
    indices.push_back(a);
    indices.push_back(b);
    indices.push_back(c);
}

void addQuad(std::vector<std::uint32_t>& indices,
             std::uint32_t a,
             std::uint32_t b,
             std::uint32_t c,
             std::uint32_t d) {
    addTriangle(indices, a, b, c);
    addTriangle(indices, a, c, d);
}

/** A closed disc: a flat top, a flat bottom and a wall round the rim. The
    rim reuses the top and bottom rings' positions with a radial normal,
    which is why the edge reads as an edge rather than as a disc with a hard
    cut round it. Used twice per reel - once for the flange and once for the
    boss the tape is clamped to.

    `centreZ` is the MID-PLANE of the disc, which is what lets the control
    bank's knobs be built round their own origin at z = 0 and placed with a
    translation afterwards. It was implicit for the reel (which is modelled
    at z = 0 anyway) and is explicit here because the knurl below needs a
    band at a depth of its own. */
void addDisc(SceneGeometry& geometry,
             const glm::vec3& centre,
             float radius,
             float halfHeight,
             int segments,
             float payload = 0.0f) {
    auto& indices = geometry.indices;
    const auto top = centre.z + halfHeight;
    const auto bottom = centre.z - halfHeight;

    const auto centreTop =
        addVertexReturningIndex(geometry, {centre.x, centre.y, top}, {0.0f, 0.0f, 1.0f}, payload);
    const auto centreBottom = addVertexReturningIndex(geometry, {centre.x, centre.y, bottom},
                                                      {0.0f, 0.0f, -1.0f}, payload);

    std::vector<juce::uint32> topRing(static_cast<size_t>(segments));
    std::vector<juce::uint32> bottomRing(static_cast<size_t>(segments));

    for (int i = 0; i < segments; ++i) {
        const auto angle = juce::MathConstants<float>::twoPi * static_cast<float>(i) /
                           static_cast<float>(segments);
        const glm::vec3 outward{std::cos(angle), std::sin(angle), 0.0f};

        topRing[static_cast<size_t>(i)] = addVertexReturningIndex(
            geometry, {centre.x + outward.x * radius, centre.y + outward.y * radius, top},
            {0.0f, 0.0f, 1.0f}, payload);

        bottomRing[static_cast<size_t>(i)] = addVertexReturningIndex(
            geometry, {centre.x + outward.x * radius, centre.y + outward.y * radius, bottom},
            {0.0f, 0.0f, -1.0f}, payload);
    }

    for (int i = 0; i < segments; ++i) {
        const auto next = static_cast<size_t>((i + 1) % segments);
        const auto here = static_cast<size_t>(i);

        addTriangle(indices, centreTop, topRing[here], topRing[next]);
        addTriangle(indices, centreBottom, bottomRing[next], bottomRing[here]);
    }

    // The wall, round the rim. Its own vertices reuse the two rings'
    // positions with a radial normal, which is what makes the edge read as
    // an edge rather than as a disc with a hard cut round it.
    for (int i = 0; i < segments; ++i) {
        const auto angle = juce::MathConstants<float>::twoPi * static_cast<float>(i) /
                           static_cast<float>(segments);
        const glm::vec3 outward{std::cos(angle), std::sin(angle), 0.0f};
        const glm::vec3 rim{centre.x + outward.x * radius, centre.y + outward.y * radius, 0.0f};

        const auto wallTop =
            addVertexReturningIndex(geometry, rim + glm::vec3(0.0f, 0.0f, top), outward, payload);
        const auto wallBottom = addVertexReturningIndex(
            geometry, rim + glm::vec3(0.0f, 0.0f, bottom), outward, payload);

        const auto next = static_cast<size_t>((i + 1) % segments);
        addQuad(indices, wallTop, wallBottom, bottomRing[next], topRing[next]);
    }
}

/** A box as six quads, optionally spun about z. The only place in the scene
    where a corner is a corner rather than a point on a circle: the head, and
    the spokes that make a reel's rotation readable at twenty pixels across. */
void addBox(SceneGeometry& geometry,
            const glm::vec3& centre,
            const glm::vec3& half,
            float rotationAboutZ = 0.0f) {
    auto& indices = geometry.indices;
    const auto cosR = std::cos(rotationAboutZ);
    const auto sinR = std::sin(rotationAboutZ);

    const auto corner = [&](float sx, float sy, float sz) -> glm::vec3 {
        const auto x = sx * half.x;
        const auto y = sy * half.y;
        return {centre.x + x * cosR - y * sinR, centre.y + x * sinR + y * cosR,
                centre.z + sz * half.z};
    };

    const glm::vec3 faceNormals[6] = {{0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f},
                                      {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
                                      {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}};

    // Each face's four corners, in the same winding, with the normal
    // rotated into the box's own frame.
    const juce::uint32 faceCorners[6][4] = {
        {0, 1, 3, 2}, // +z
        {4, 6, 7, 5}, // -z
        {1, 5, 7, 3}, // +x
        {2, 0, 4, 6}, // -x
        {3, 7, 5, 1}, // +y
        {2, 6, 4, 0}  // -y
    };

    const glm::vec3 points[8] = {corner(-1.0f, -1.0f, -1.0f), corner(1.0f, -1.0f, -1.0f),
                                 corner(-1.0f, 1.0f, -1.0f),  corner(1.0f, 1.0f, -1.0f),
                                 corner(-1.0f, -1.0f, 1.0f),  corner(1.0f, -1.0f, 1.0f),
                                 corner(-1.0f, 1.0f, 1.0f),   corner(1.0f, 1.0f, 1.0f)};

    for (int face = 0; face < 6; ++face) {
        const auto &n = faceNormals[face];
        const auto rotatedNormal = glm::vec3(n.x * cosR - n.y * sinR, n.x * sinR + n.y * cosR, n.z);

        juce::uint32 ids[4];

        for (int cornerIndex = 0; cornerIndex < 4; ++cornerIndex)
            ids[cornerIndex] = addVertexReturningIndex(
                geometry, points[faceCorners[face][cornerIndex]], rotatedNormal);

        addQuad(indices, ids[0], ids[1], ids[2], ids[3]);
    }
}

/** One of the reel's three spokes: a box spun out to its own angle, running
    from inside the boss to just short of the flange's rim, and sitting clear
    above the pack so the one part a user counts turns on is never buried in
    tape. */
void addSpoke(SceneGeometry& geometry, float angle) {
    addBox(geometry, {0.58f * std::cos(angle), 0.58f * std::sin(angle), 0.145f},
           {0.40f, 0.055f, 0.022f}, angle);
}

/** The knurled grip round a knob's rim: one flat-sided prism per segment,
    each carrying its own outward normal.

    A smooth cylinder lights as one continuous band of highlight and reads as
    plastic. Real knurling is a ring of tiny flats, and the reason to model it
    rather than to texture it is that the flats catch the light in STRIPES:
    the highlight jumps from facet to facet as the knob turns, which is the
    cue that says a knob is moving even when its index mark is a few pixels
    long.

    The prisms span the knob's barrel only - the face above and the back below
    are the flat discs from addDisc - so the knurl is a band round the side
    rather than a replacement for the whole cylinder. */
void addKnurl(SceneGeometry& geometry,
              float radius,
              float bottomZ,
              float topZ,
              int segments) {
    auto& indices = geometry.indices;
    const auto step = juce::MathConstants<float>::twoPi / static_cast<float>(segments);

    for (int i = 0; i < segments; ++i) {
        const auto angle = step * static_cast<float>(i);
        const glm::vec2 here{std::cos(angle), std::sin(angle)};
        const glm::vec2 next{std::cos(angle + step), std::sin(angle + step)};

        // The facet's own outward direction, re-normalised: a chord of the
        // circle is shorter than its arc, and a normal left at the chord's
        // length would dim every facet by its own cosine.
        const glm::vec2 facet{here.x + next.x, here.y + next.y};
        const auto facetLength = std::max(glm::length(facet), 0.0001f);
        const glm::vec3 outward{facet.x / facetLength, facet.y / facetLength, 0.0f};

        const auto corner = [&](const glm::vec2 &direction, float z) {
            return glm::vec3(direction.x * radius, direction.y * radius, z);
        };

        const auto a = addVertexReturningIndex(geometry, corner(here, topZ), outward);
        const auto b = addVertexReturningIndex(geometry, corner(next, topZ), outward);
        const auto c = addVertexReturningIndex(geometry, corner(next, bottomZ), outward);
        const auto d = addVertexReturningIndex(geometry, corner(here, bottomZ), outward);

        addQuad(indices, a, b, c, d);
    }
}

glm::vec3 catmullRom(
    const glm::vec3 &p0, const glm::vec3 &p1, const glm::vec3 &p2, const glm::vec3 &p3, float t) {
    const auto t2 = t * t;
    const auto t3 = t2 * t;

    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

/** Pastes the precision literal through, and routes the source through
    JUCE's own v3 translators, which prepend `#version 150` and rewrite
    attribute/varying/gl_FragColor when - and only when - the context is a
    3.2 core profile. Below that they hand the text back untouched and the
    driver reads it as GLSL 1.10. */
juce::String prepare(const char *source, bool isVertexShader) {
    const auto translated = isVertexShader
                                ? juce::OpenGLHelpers::translateVertexShaderToV3(source)
                                : juce::OpenGLHelpers::translateFragmentShaderToV3(source);

    return translated.replace("TAPE_SCENE_HIGHP", TAPE_SCENE_HIGHP);
}
} // namespace

//==============================================================================
TapeScene::TapeScene() {
    setOpaque(true);
    setInterceptsMouseClicks(true, false);
    setWantsKeyboardFocus(false);

    // A custom renderer, not a component painter: the editor's own context draws
    // the 2D panel, and this one draws the transport into this component only.
    openGLContext.setComponentPaintingEnabled(false);
    openGLContext.setContinuousRepainting(false);
    // Multi-sampled anti-aliasing for the deck's own surface: the scene's edges
    // (reel flanges, panel bevels) are otherwise aliased at the framebuffer's
    // native resolution. sokol records into JUCE's framebuffer, so the context
    // has to advertise the matching sample count first.
    openGLContext.setMultisamplingEnabled(true);
    // The deck's own surface is display-locked: one swap per frame the transport
    // actually changes, never a multiple of the refresh. That is what v-sync
    // wants and what G-Sync / FreeSync / Adaptive-Sync vary the panel around.
    openGLContext.setSwapInterval(1);
}

TapeScene::~TapeScene() {
    // Detaching invokes openGLContextClosing() on the GL thread, which owns
    // deletion of GL buffers and the shader program.
    openGLContext.detach();
}

void TapeScene::setTapeHardwareState (const TapeHardwareState& next) noexcept
{
    const bool changed = (hwState.themeChoice != next.themeChoice)
                         || (hwState.tapeType != next.tapeType)
                         || (hwState.speedIndex != next.speedIndex)
                         || (hwState.tracksIndex != next.tracksIndex)
                         || std::abs (hwState.drive - next.drive) > 0.004f
                         || std::abs (hwState.bias - next.bias) > 0.004f
                         || std::abs (hwState.flux - next.flux) > 0.004f
                         || std::abs (hwState.wear - next.wear) > 0.004f
                         || std::abs (hwState.mechanics - next.mechanics) > 0.004f
                         || std::abs (hwState.mixPct - next.mixPct) > 0.5f
                         || (hwState.transportMode != next.transportMode)
                         || (hwState.spindown != next.spindown)
                         || (hwState.bypassed != next.bypassed);
    hwState = next;
    if (changed)
        repaint();
}

void TapeScene::setAudioState(float newOutputLevel,
                              float newDrive,
                              float newGainReduction,
                              float newWowFlutter,
                              float newTransportSpeed,
                              float newOutputPeak) noexcept {
    const float nextLevel = juce::jlimit(0.0f, 1.0f, newOutputLevel);
    const float nextPeak = juce::jlimit(0.0f, 1.0f, newOutputPeak);
    const float nextDrive = juce::jlimit(0.0f, 1.0f, newDrive);
    const float nextGr = juce::jlimit(0.0f, 1.0f, newGainReduction);
    const float nextFlutter = juce::jlimit(-1.0f, 1.0f, newWowFlutter);
    const float nextSpeed = juce::jlimit(0.0f, 1.0f, newTransportSpeed);

    const bool changed = std::abs(nextLevel - outputLevel.load(std::memory_order_relaxed)) > 0.002f
                         || std::abs(nextPeak - outputPeak.load(std::memory_order_relaxed)) > 0.002f
                         || std::abs(nextDrive - drive.load(std::memory_order_relaxed)) > 0.002f
                         || std::abs(nextGr - gainReduction.load(std::memory_order_relaxed)) > 0.002f
                         || std::abs(nextFlutter - wowFlutter.load(std::memory_order_relaxed)) > 0.005f
                         || std::abs(nextSpeed - transportSpeed.load(std::memory_order_relaxed)) > 0.002f;

    outputLevel.store(nextLevel, std::memory_order_relaxed);
    outputPeak.store(nextPeak, std::memory_order_relaxed);
    drive.store(nextDrive, std::memory_order_relaxed);
    gainReduction.store(nextGr, std::memory_order_relaxed);
    wowFlutter.store(nextFlutter, std::memory_order_relaxed);
    transportSpeed.store(nextSpeed, std::memory_order_relaxed);

    const bool reduced = reducedMotion.load(std::memory_order_relaxed);
    const double nowSeconds = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = lastCpuTickSeconds > 0.0
                         ? juce::jlimit(0.0f, 0.1f, static_cast<float>(nowSeconds - lastCpuTickSeconds))
                         : (1.0f / 60.0f);
    lastCpuTickSeconds = nowSeconds;

    const float speedMul = (hwState.speedIndex == 0) ? 0.55f
                           : (hwState.speedIndex == 2 ? 1.95f : 1.0f);
    const float wobbleMul = 1.0f + nextFlutter * (0.04f + 0.12f * hwState.mechanics);
    const bool reelsMoving = ! reduced && ! hwState.bypassed && nextSpeed > 0.001f && speedMul > 0.0f;
    if (reelsMoving) {
        cpuReelAngle = std::fmod(cpuReelAngle + dt * 2.15f * nextSpeed * speedMul * wobbleMul,
                                 juce::MathConstants<float>::twoPi);
    }

    if (reelsMoving || changed) {
        repaint();
        if (openGLContext.isAttached())
            openGLContext.triggerRepaint();
    }
}

juce::uint64 TapeScene::uniformRevision() const noexcept {
    return uniformRevisionCount.load(std::memory_order_relaxed);
}

void TapeScene::setControlValues(const float *values, int count) noexcept {
    uniformRevisionCount.fetch_add(1, std::memory_order_relaxed);

    // A caller that hands over fewer values than the bank holds leaves the rest
    // at the panel's rest position rather than retaining a stale angle.
    const auto usable = values != nullptr ? juce::jlimit(0, bankKnobCount, count) : 0;

    for (int i = 0; i < bankKnobCount; ++i)
        knobValues[static_cast<std::size_t>(i)].store(i < usable ? values[i] : 0.5f,
                                                      std::memory_order_relaxed);

    repaint();
}

void TapeScene::setPalette(juce::Colour background,
                           juce::Colour body,
                           juce::Colour highlight,
                           juce::Colour tape) noexcept {
    // Colours cross the same thread boundary as the floats, so they travel as
    // the packed form they already are rather than as a Colour - which holds a
    // pointer into JUCE's named-colour table and must not be copied between
    // threads.
    uniformRevisionCount.fetch_add(1, std::memory_order_relaxed);

    backgroundColour.store(background.getARGB(), std::memory_order_relaxed);
    bodyColour.store(body.getARGB(), std::memory_order_relaxed);
    highlightColour.store(highlight.getARGB(), std::memory_order_relaxed);
    tapeColour.store(tape.getARGB(), std::memory_order_relaxed);

    repaint();
}

void TapeScene::setSceneEnabled(bool shouldBeEnabled) {
    // The CALLER decides: openGL here means the editor resolved the running
    // backend to OpenGL, whether this build was configured for OpenGL, SOKOL or
    // a staged native value. Gating this on configuredBackend() made the one
    // complete GPU fallback unreachable in every non-OpenGL build.
    sceneEnabled = shouldBeEnabled;
    if (sceneEnabled) {
        attachAttemptsLeft = openGLContext.isAttached() ? 0 : 90;
        serviceContextAttachment();
    } else {
        attachAttemptsLeft = 0;
        openGLContext.detach();
    }
}

void TapeScene::serviceContextAttachment() {
    if (!sceneEnabled || openGLContext.isAttached() || attachAttemptsLeft <= 0)
        return;

    --attachAttemptsLeft;
    openGLContext.attachTo(*this);
    if (openGLContext.isAttached())
        attachAttemptsLeft = 0;
}

void TapeScene::paint(juce::Graphics &g) {
    const auto width = static_cast<float>(getWidth());
    const auto height = static_cast<float>(getHeight());
    if (width <= 0.0f || height <= 0.0f)
        return;

    const auto background = juce::Colour(backgroundColour.load(std::memory_order_relaxed));
    const auto highlight = juce::Colour(highlightColour.load(std::memory_order_relaxed));
    const auto tape = juce::Colour(tapeColour.load(std::memory_order_relaxed));
    const auto level = outputLevel.load(std::memory_order_relaxed);
    const auto peak = outputPeak.load(std::memory_order_relaxed);
    const auto flutter = std::abs(wowFlutter.load(std::memory_order_relaxed));

    const auto angle = cpuReelAngle;

    // 1. Seamless integrated stage: NO hard rectangular inner TV-frame box around the reels!
    //    When the transparent-matte studio hero PNG is active, the brushed-aluminum reels rest
    //    directly on the smoked-glass Module Canvas with only a soft grounded floor shadow.
    const auto deckBounds = juce::Rectangle<float>(0.0f, 0.0f, width, height);
    const bool isLightBg = background.getPerceivedBrightness() > 0.55f;
    const auto deckBed = isLightBg ? background.darker(0.14f) : juce::Colour(0xff0c1017);

    const bool showHud = height >= 112.0f && width >= 340.0f;
    const float hudReserve = showHud ? 28.0f : 4.0f;
    const float stageH = height - hudReserve;

    // 2. Pure Blender Cycles OptiX 3/4 mastering tape deck (6 themes + 6 reel styles + 3 oxide ribbons + 4 deck-state overlays + 4 live VU needles)
    const auto themesAtlas = j37panel::assets::cachedImage ("tape_3d_themes_png");
    const auto ribbonAtlas = j37panel::assets::cachedImage ("tape_3d_ribbon_png");
    const auto studerReels = j37panel::assets::cachedImage ("tape_3d_reels_studer_png");
    const auto ampexReels = j37panel::assets::cachedImage ("tape_3d_reels_ampex_png");
    const auto vintageReels = j37panel::assets::cachedImage ("tape_3d_reels_vintage_png");
    const auto revoxReels = j37panel::assets::cachedImage ("tape_3d_reels_revox_png");
    const auto basfReels = j37panel::assets::cachedImage ("tape_3d_reels_basf_png");
    const auto masterReels = j37panel::assets::cachedImage ("tape_3d_reels_master_png");
    const auto statesAtlas = j37panel::assets::cachedImage ("tape_3d_states_png");
    bool drewHeroArt = false;

    if (themesAtlas.isValid() && studerReels.isValid() && ampexReels.isValid()) {
        namespace hw = j37::hw3d;
        const int themeIdx = juce::jlimit (0, 5, static_cast<int> (hwState.themeChoice));
        const int tCol = themeIdx % 3;
        const int tRow = themeIdx / 3;

        const auto stageBox = juce::Rectangle<float> (2.0f, 0.0f,
                                                      juce::jmax (64.0f, width - 4.0f),
                                                      juce::jmax (44.0f, stageH + 8.0f));
        const float tileAspect = static_cast<float> (hw::kTapeTileW) / static_cast<float> (hw::kTapeTileH);
        const float maxW = stageBox.getWidth();
        const float maxH = stageBox.getHeight();
        float dw = maxW;
        float dh = dw / tileAspect;
        if (dh > maxH) {
            dh = maxH;
            dw = dh * tileAspect;
        }
        const auto dst = juce::Rectangle<float> (stageBox.getCentreX() - dw * 0.5f,
                                                 stageBox.getCentreY() - dh * 0.5f,
                                                 dw, dh);
        const int dstX = juce::roundToInt (dst.getX());
        const int dstY = juce::roundToInt (dst.getY());
        const int dstW = juce::roundToInt (dst.getWidth());
        const int dstH = juce::roundToInt (dst.getHeight());

        const bool poweredOff = hwState.bypassed;
        if (! isLightBg && ! poweredOff && level > 0.03f) {
            juce::ColourGradient liveGlow (highlight.withAlpha (0.06f * level),
                                           dst.getCentreX(), dst.getCentreY(),
                                           juce::Colours::transparentBlack,
                                           dst.getCentreX(), dst.getBottom() + 14.0f, true);
            g.setGradientFill (liveGlow);
            g.fillRoundedRectangle (deckBounds, 8.0f);
        }

        // Layer 1: Full Cycles 3/4 mastering deck (headblock, rollers, capstan, pinch roller, keys, empty motor bays)
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (poweredOff ? 0.72f : 1.0f);
        g.drawImage (themesAtlas, dstX, dstY, dstW, dstH,
                     tCol * hw::kTapeTileW, tRow * hw::kTapeTileH,
                     hw::kTapeTileW, hw::kTapeTileH, false);

        const int stockIdx = juce::jlimit (0, 11, hwState.tapeType);
        // 6 unique 3D NAB reel styles across the 12 tape stocks:
        // 0=Studer (6w silver), 1=Ampex (3w black), 2=Vintage (3w gold),
        // 3=Revox (3w bronze),  4=BASF (6w cobalt), 5=Master (3w silver+crimson)
        static constexpr int kStockToReel[12] { 0, 1, 2, 0, 1, 5, 4, 4, 3, 2, 5, 3 };
        static constexpr int kReelToRib[6]    { 0, 2, 1, 1, 2, 0 };
        const int reelStyle = kStockToReel[stockIdx];
        const int ribIdx = (ribbonAtlas.getWidth() >= hw::kTapeTileW * 3)
                               ? kReelToRib[reelStyle]
                               : ((reelStyle == 1 || reelStyle == 4) ? 1 : 0);

        // Layer 2: Real 3D Cycles holdout magnetic tape ribbon wrapped around rollers & 3 heads
        if (ribbonAtlas.isValid()) {
            g.drawImage (ribbonAtlas, dstX, dstY, dstW, dstH,
                         ribIdx * hw::kTapeTileW, 0,
                         hw::kTapeTileW, hw::kTapeTileH, false);
        }

        // Layer 3: True 3D perspective Cycles 8-frame rotating NAB reel filmstrip (zero 2D affine distortion!)
        const bool sixWindow = (reelStyle == 0 || reelStyle == 4);
        const float symRad = sixWindow ? (juce::MathConstants<float>::twoPi / 6.0f)
                                       : (juce::MathConstants<float>::twoPi / 3.0f);
        const float phase = std::fmod (std::fmod (angle, symRad) + symRad, symRad) / symRad;
        const int frameIdx = juce::jlimit (0, hw::kTapeReelFrames - 1,
                                           static_cast<int> (std::floor (phase * static_cast<float> (hw::kTapeReelFrames))));
        const int rCol = frameIdx % hw::kTapeReelCols;
        const int rRow = frameIdx / hw::kTapeReelCols;
        const auto& reelsAtlas = (reelStyle == 1) ? ampexReels
                                 : ((reelStyle == 2 && vintageReels.isValid()) ? vintageReels
                                 : ((reelStyle == 3 && revoxReels.isValid()) ? revoxReels
                                 : ((reelStyle == 4 && basfReels.isValid()) ? basfReels
                                 : ((reelStyle == 5 && masterReels.isValid()) ? masterReels : studerReels))));
        const auto reelDst = juce::Rectangle<float> (
            dst.getX() + hw::kTapeReelCrop.u0 * dw,
            dst.getY() + hw::kTapeReelCrop.v0 * dh,
            (hw::kTapeReelCrop.u1 - hw::kTapeReelCrop.u0) * dw,
            (hw::kTapeReelCrop.v1 - hw::kTapeReelCrop.v0) * dh);
        g.drawImage (reelsAtlas,
                     juce::roundToInt (reelDst.getX()), juce::roundToInt (reelDst.getY()),
                     juce::roundToInt (reelDst.getWidth()), juce::roundToInt (reelDst.getHeight()),
                     rCol * hw::kTapeReelTileW, rRow * hw::kTapeReelTileH,
                     hw::kTapeReelTileW, hw::kTapeReelTileH, false);

        // Layer 3a: Track-mode headblock bridge (0=2trk, 1=2+3, 2=3trk) & 30-IPS brass capstan flywheel
        if (statesAtlas.isValid()) {
            const int trkIdx = juce::jlimit (0, 2, hwState.tracksIndex);
            g.drawImage (statesAtlas, dstX, dstY, dstW, dstH,
                         trkIdx * hw::kTapeTileW, 0,
                         hw::kTapeTileW, hw::kTapeTileH, false);
            if (hwState.speedIndex == 2) {
                g.drawImage (statesAtlas, dstX, dstY, dstW, dstH,
                             3 * hw::kTapeTileW, 0,
                             hw::kTapeTileW, hw::kTapeTileH, false);
            }
        }

        // Layer 3b: 4 live deflecting analog VU galvanometer needles driven by level/drive/flux (rest at 0 when bypassed)
        g.setOpacity (1.0f);
        const float vuDrive = poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, level * 0.85f + hwState.drive * 0.35f);
        const float vuVals[4] = {
            poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, vuDrive * 0.92f + 0.04f * std::sin (angle * 2.0f)),
            poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, vuDrive * 1.00f - 0.03f * std::sin (angle * 2.0f)),
            poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, hwState.flux * 0.65f + vuDrive * 0.35f),
            poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, hwState.bias * 0.55f + vuDrive * 0.45f)
        };
        for (std::size_t vi = 0; vi < 4; ++vi) {
            const auto& vn = hw::kTapeVus[vi];
            if (vn.r > 0.004f) {
                const float cx = dst.getX() + vn.cx * dw;
                const float cy = dst.getY() + vn.cy * dh;
                const float rad = vn.r * dh;
                const float pivY = cy + rad * 0.72f;
                const float needleAng = juce::jmap (vuVals[vi], 0.0f, 1.0f, -0.68f, 0.68f);
                const float len = rad * 1.18f;
                const float tipX = cx + std::sin (needleAng) * len;
                const float tipY = pivY - std::cos (needleAng) * len;
                g.setColour (juce::Colours::black.withAlpha (0.28f));
                g.drawLine (cx + 0.8f, pivY + 0.8f, tipX + 0.8f, tipY + 0.8f, juce::jmax (0.9f, rad * 0.06f));
                g.setColour (vuVals[vi] > 0.86f ? juce::Colour (0xffd92d20) : juce::Colour (0xff14161a));
                g.drawLine (cx, pivY, tipX, tipY, juce::jmax (0.9f, rad * 0.06f));
            }
        }

        // Layer 4: Optical LEDs, power switch & LCD powered-state cues
        const float pwrLedX = dst.getX() + 0.700f * dw;
        const float pwrLedY = dst.getY() + 0.805f * dh;
        const float pwrTogX = dst.getX() + 0.700f * dw;
        const float pwrTogY = dst.getY() + 0.742f * dh;
        const float pwrLedR = juce::jmax (3.5f, dw * 0.0085f);

        if (! poweredOff) {
            // Map active LED identically to physical transport keys (0=STOP, 1=PLAY, 2=START, 3=SPINDOWN, 4=SPEED).
            const int activeKey = hwState.spindown ? 3
                                  : (hwState.transportMode == 2 ? 2
                                     : (hwState.transportMode == 1 ? 1 : 0));
            const auto kp = hw::kTapeKeyLeds[static_cast<std::size_t> (activeKey)];
            const float lx = dst.getX() + kp.x * dw;
            const float ly = dst.getY() + kp.y * dh;
            const juce::Colour keyLed = hwState.spindown ? juce::Colour (0xffff9f0a)
                                        : (hwState.transportMode == 1 ? juce::Colour (0xff34d399)
                                           : (hwState.transportMode == 2 ? juce::Colour (0xff38bdf8)
                                              : juce::Colour (0xffef4444)));
            const float barW = juce::jmax (5.0f, dw * 0.015f);
            const float barH = juce::jmax (1.8f, dh * 0.007f);
            g.setColour (keyLed.withAlpha (0.42f));
            g.fillRoundedRectangle (lx - barW * 0.65f, ly - barH * 1.15f, barW * 1.3f, barH * 2.3f, barH);
            g.setColour (keyLed.brighter (0.18f));
            g.fillRoundedRectangle (lx - barW * 0.45f, ly - barH * 0.5f, barW * 0.9f, barH, barH * 0.5f);

            // Subtle amber LED on key 4 (TAPE SPEED) when running non-default speed (not 15 ips).
            if (hwState.speedIndex != 1) {
                const auto mp = hw::kTapeKeyLeds[4];
                const float mx = dst.getX() + mp.x * dw;
                const float my = dst.getY() + mp.y * dh;
                g.setColour (juce::Colour (0xfffbbf24).withAlpha (0.90f));
                g.fillRoundedRectangle (mx - barW * 0.4f, my - barH * 0.45f, barW * 0.8f, barH * 0.9f, barH * 0.45f);
            }

            // Live red power pilot halo over the right-front power LED
            juce::ColourGradient pGrad (juce::Colour (0xffff3b30).withAlpha (0.72f), pwrLedX, pwrLedY,
                                        juce::Colours::transparentBlack, pwrLedX + pwrLedR * 2.0f, pwrLedY, true);
            g.setGradientFill (pGrad);
            g.fillEllipse (pwrLedX - pwrLedR * 2.0f, pwrLedY - pwrLedR * 2.0f, pwrLedR * 4.0f, pwrLedR * 4.0f);
        } else {
            // Extinguish green backlit LCD screen to dark unlit glass
            juce::Path lcdQuad;
            lcdQuad.startNewSubPath (dst.getX() + 0.181f * dw, dst.getY() + 0.578f * dh);
            lcdQuad.lineTo (dst.getX() + 0.287f * dw, dst.getY() + 0.602f * dh);
            lcdQuad.lineTo (dst.getX() + 0.287f * dw, dst.getY() + 0.656f * dh);
            lcdQuad.lineTo (dst.getX() + 0.181f * dw, dst.getY() + 0.631f * dh);
            lcdQuad.closeSubPath();
            g.setColour (juce::Colour (0xf2101518));
            g.fillPath (lcdQuad);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.strokePath (lcdQuad, juce::PathStrokeType (1.0f));

            // Mask baked-in green/amber/red status LEDs with dark unlit lens caps
            const auto drawDarkLed = [&] (float u, float v, float rMul) {
                const float lx = dst.getX() + u * dw;
                const float ly = dst.getY() + v * dh;
                const float r = juce::jmax (2.6f, dw * rMul);
                juce::ColourGradient dGrad (juce::Colour (0xff2b3038), lx - r * 0.25f, ly - r * 0.25f,
                                            juce::Colour (0xff12151a), lx + r, ly + r, true);
                g.setGradientFill (dGrad);
                g.fillEllipse (lx - r, ly - r, r * 2.0f, r * 2.0f);
                g.setColour (juce::Colours::white.withAlpha (0.14f));
                g.drawEllipse (lx - r, ly - r, r * 2.0f, r * 2.0f, 0.7f);
            };
            drawDarkLed (0.326f, 0.696f, 0.0062f);
            drawDarkLed (0.352f, 0.702f, 0.0062f);
            drawDarkLed (0.700f, 0.805f, 0.0072f);

            // Draw physical chrome power toggle flipped DOWN (OFF)
            const float leverLen = juce::jmax (7.0f, dh * 0.032f);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillEllipse (pwrTogX - pwrLedR * 0.9f, pwrTogY - pwrLedR * 0.7f, pwrLedR * 1.8f, pwrLedR * 1.4f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawLine (pwrTogX + 0.8f, pwrTogY + 1.0f, pwrTogX + 0.8f, pwrTogY + leverLen + 1.5f, 3.0f);
            g.setColour (juce::Colour (0xffaeb5bf));
            g.drawLine (pwrTogX, pwrTogY, pwrTogX, pwrTogY + leverLen, 2.4f);
            g.setColour (juce::Colour (0xffe5e9ef));
            g.fillEllipse (pwrTogX - 2.0f, pwrTogY + leverLen - 1.5f, 4.0f, 4.0f);

            // Restrained POWER OFF badge
            const auto offBadge = juce::Rectangle<float> (dst.getX() + 10.0f, dst.getBottom() - 22.0f, 76.0f, 16.0f);
            g.setColour (juce::Colour (0xc80b0e13));
            g.fillRoundedRectangle (offBadge, 4.0f);
            g.setColour (juce::Colour (0x66ef4444));
            g.drawRoundedRectangle (offBadge, 4.0f, 0.9f);
            g.setColour (juce::Colour (0xff525866));
            g.fillEllipse (offBadge.getX() + 6.0f, offBadge.getCentreY() - 2.5f, 5.0f, 5.0f);
            g.setColour (juce::Colours::white.withAlpha (0.72f));
            g.setFont (j37panel::numericFont (8.2f, juce::Font::bold));
            g.drawText ("POWER OFF", offBadge.withTrimmedLeft (13.0f).toNearestInt(),
                        juce::Justification::centred, false);
        }

        drewHeroArt = true;
    }

    // Legacy 3D mesh fallback if Cycles assets are absent
    if (! drewHeroArt) {
    namespace sw = j37::render::sw3d;
    const auto reelMesh = j37::render::loadEmbeddedModel("model_reel_flange");
    const auto headMesh = j37::render::loadEmbeddedModel("model_head_block");
    const auto rollerMesh = j37::render::loadEmbeddedModel("model_guide_roller");
    const bool has3dDeck = (reelMesh != nullptr && headMesh != nullptr && rollerMesh != nullptr);

    const int renderW = juce::jlimit(64, 620, juce::roundToInt(width - 4.0f));
    const int renderH = juce::jlimit(48, 250, juce::roundToInt(stageH + 6.0f));
    if (has3dDeck) {
        const float transfer = juce::jlimit(0.0f, 1.0f, tapeTransfer);
        const float displayAngle = angle + 0.28f;
        juce::uint64 key = 1469598103934665603ULL;
        auto mixKey = [&](juce::uint64 v) noexcept {
            key ^= v;
            key *= 1099511628211ULL;
        };
        mixKey(static_cast<juce::uint64>(renderW));
        mixKey(static_cast<juce::uint64>(renderH));
        mixKey(isLightBg ? 1ULL : 0ULL);
        mixKey(static_cast<juce::uint64>(juce::roundToInt(displayAngle * 90.0f) + 100000));
        mixKey(static_cast<juce::uint64>(juce::roundToInt(transfer * 100.0f)));
        mixKey(static_cast<juce::uint64>(juce::roundToInt(level * 40.0f)));
        mixKey(static_cast<juce::uint64>(tape.getARGB()));
        mixKey(static_cast<juce::uint64>(highlight.getARGB()));

        if (! swCachedImage.isValid() || swCacheKey != key) {
            static const j37::render::SceneMesh plateMesh = sw::makeBoxMesh(2.04f, 1.02f, 0.068f);
            static const j37::render::SceneMesh packUnitMesh = sw::makeCylinderMesh(1.0f, 0.038f, 36);
            static const j37::render::SceneMesh ribbonSegMesh = sw::makeBoxMesh(1.0f, 0.011f, 0.034f);

            const sw::Vec3 tapeOxide {
                tape.getFloatRed() * 0.48f + 0.14f,
                tape.getFloatGreen() * 0.34f + 0.06f,
                tape.getFloatBlue() * 0.24f + 0.03f
            };
            const sw::Vec3 accentLin {
                highlight.getFloatRed(),
                highlight.getFloatGreen(),
                highlight.getFloatBlue()
            };

            const sw::Material aluReelMat { sw::MaterialKind::brushedMetal, { 0.84f, 0.86f, 0.90f }, accentLin, 0.90f, 0.22f, 0.0f, 1.0f, 1.0f };
            const sw::Material chromeMat { sw::MaterialKind::standard, { 0.88f, 0.90f, 0.94f }, accentLin, 0.95f, 0.16f, 0.0f, 1.0f, 1.0f };
            const sw::Material headMat { sw::MaterialKind::standard, { 0.72f, 0.76f, 0.82f }, accentLin, 0.88f, 0.24f, 0.0f, 1.0f, 1.0f };
            const sw::Material packMat { sw::MaterialKind::brushedMetal, tapeOxide, accentLin, 0.14f, 0.40f, 0.0f, 1.0f, 1.0f };
            const sw::Material plateMat { sw::MaterialKind::standard,
                                          isLightBg ? sw::Vec3 { 0.22f, 0.24f, 0.28f } : sw::Vec3 { 0.13f, 0.145f, 0.18f },
                                          accentLin,
                                          isLightBg ? 0.65f : 0.74f,
                                          isLightBg ? 0.28f : 0.26f,
                                          0.0f, 1.0f, 1.0f };
            const sw::Material ribbonMat { sw::MaterialKind::standard, tapeOxide * 0.92f, accentLin, 0.16f, 0.34f, 0.0f, 1.0f, 1.0f };

            std::vector<sw::DrawItem> draws;
            draws.reserve(14);

            // Subtle machined transport plate supporting the reels, rollers & headblock
            draws.push_back({ &plateMesh, sw::Mat4::translate(0.0f, 0.02f, -0.072f), plateMat });

            // Twin NAB reels + live radial tape packs visible through the 3 open cutouts
            const float packLeftR = 0.145f + 0.155f * (1.0f - transfer);
            const float packRightR = 0.145f + 0.155f * transfer;
            const auto leftReelM = sw::Mat4::multiply(
                sw::Mat4::translate(-0.49f, 0.14f, 0.044f),
                sw::Mat4::multiply(sw::Mat4::rotateZ(-displayAngle),
                                   sw::Mat4::scale(0.365f, 0.365f, 0.365f)));
            const auto rightReelM = sw::Mat4::multiply(
                sw::Mat4::translate(0.49f, 0.14f, 0.044f),
                sw::Mat4::multiply(sw::Mat4::rotateZ(-displayAngle * 1.03f + 0.18f),
                                   sw::Mat4::scale(0.365f, 0.365f, 0.365f)));
            const auto leftPackM = sw::Mat4::multiply(
                sw::Mat4::translate(-0.49f, 0.14f, 0.008f),
                sw::Mat4::scale(packLeftR, packLeftR, 1.0f));
            const auto rightPackM = sw::Mat4::multiply(
                sw::Mat4::translate(0.49f, 0.14f, 0.008f),
                sw::Mat4::scale(packRightR, packRightR, 1.0f));

            draws.push_back({ &packUnitMesh, leftPackM, packMat });
            draws.push_back({ &packUnitMesh, rightPackM, packMat });
            draws.push_back({ reelMesh.get(), leftReelM, aluReelMat });
            draws.push_back({ reelMesh.get(), rightReelM, aluReelMat });

            // Sculpted brushed-steel central headblock bridge
            draws.push_back({ headMesh.get(),
                              sw::Mat4::multiply(sw::Mat4::translate(0.0f, -0.34f, 0.018f),
                                                 sw::Mat4::scale(1.22f, 1.18f, 1.15f)),
                              headMat });

            // Four precision flanged chrome tape guide rollers with clean clearance from reels
            const sw::Vec3 rollerPos[4] = {
                { -0.74f, -0.25f, 0.008f },
                { -0.25f, -0.34f, 0.008f },
                {  0.25f, -0.34f, 0.008f },
                {  0.74f, -0.25f, 0.008f }
            };
            for (const auto& rp : rollerPos)
                draws.push_back({ rollerMesh.get(),
                                  sw::Mat4::multiply(sw::Mat4::translate(rp.x, rp.y, rp.z),
                                                     sw::Mat4::scale(1.12f, 1.12f, 1.12f)),
                                  chromeMat });

            // 3D magnetic oxide tape ribbon path bridging reels -> rollers -> headblock
            auto addRibbon = [&](float x0, float y0, float x1, float y1) {
                const float dx = x1 - x0;
                const float dy = y1 - y0;
                const float len = std::sqrt(dx * dx + dy * dy);
                if (len < 1.0e-3f) return;
                const float ang = std::atan2(dy, dx);
                draws.push_back({ &ribbonSegMesh,
                                  sw::Mat4::multiply(sw::Mat4::translate((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0.009f),
                                                     sw::Mat4::multiply(sw::Mat4::rotateZ(ang),
                                                                        sw::Mat4::scale(len, 1.0f, 1.0f))),
                                  ribbonMat });
            };
            addRibbon(-0.49f - packLeftR * 0.92f, 0.14f - packLeftR * 0.25f, -0.74f, -0.25f);
            addRibbon(-0.74f, -0.25f, -0.25f, -0.34f);
            addRibbon(-0.25f, -0.34f,  0.25f, -0.34f);
            addRibbon( 0.25f, -0.34f,  0.74f, -0.25f);
            addRibbon( 0.74f, -0.25f,  0.49f + packRightR * 0.92f, 0.14f - packRightR * 0.25f);

            sw::SceneConfig cfg;
            cfg.eye = { 0.0f, -1.86f, 1.34f };
            cfg.target = { 0.0f, -0.04f, 0.01f };
            cfg.up = { 0.0f, 0.0f, 1.0f };
            cfg.fovDeg = 27.0f;
            cfg.darkTheme = ! isLightBg;
            cfg.enableShadow = true;
            cfg.yUp = false;
            cfg.shadowCenter = { 0.0f, -0.02f, -0.105f };
            cfg.shadowRadiusU = 1.18f;
            cfg.shadowRadiusV = 0.66f;
            cfg.shadowAlpha = isLightBg ? 0.26f : 0.48f;

            sw::render(renderW, renderH, draws, cfg, swSsBuffer, swOutBuffer, true);
            sw::blitToJuceImage(swOutBuffer, swCachedImage);
            swCacheKey = key;
        }

        if (swCachedImage.isValid()) {
            const auto artBox = juce::Rectangle<float>(2.0f, 0.0f, width - 4.0f, juce::jmax(32.0f, stageH + 6.0f));
            j37panel::drawSmoothImage(g, swCachedImage, artBox, juce::RectanglePlacement::centred);
            drewHeroArt = true;
        }
    }
    }

    if (! drewHeroArt) {
        g.setColour(deckBed.withAlpha(isLightBg ? 0.92f : 0.84f));
        g.fillRoundedRectangle(deckBounds, 8.0f);
        // Subtle metallic desk horizon sheen below the headblock
        juce::ColourGradient tableGlow(juce::Colours::white.withAlpha(isLightBg ? 0.12f : 0.035f),
                                       width * 0.5f, height * 0.56f,
                                       juce::Colours::transparentBlack,
                                       width * 0.5f, height * 0.98f, true);
        g.setGradientFill(tableGlow);
        g.fillRoundedRectangle(deckBounds, 8.0f);

        const float rx = juce::jmin(width * 0.215f, stageH * 0.72f);
    const float ry = rx * 0.48f; // 28-deg studio tabletop perspective foreshortening
    const float deckY = stageH * 0.45f;
    const float leftX = width * 0.5f - rx * 1.16f;
    const float rightX = width * 0.5f + rx * 1.16f;
    const float flangeGap = juce::jmax(5.0f, ry * 0.23f);

    const auto drawAnisotropicReel = [&](float cx, float cy, float rot, float tapeFill) {
        // 1) Multi-layer soft ambient occlusion contact shadow on the studio deck
        for (int sh = 0; sh < 3; ++sh) {
            const float spread = 1.04f + static_cast<float>(sh) * 0.06f;
            const float dropY = flangeGap * (1.25f + static_cast<float>(sh) * 0.35f);
            g.setColour(juce::Colours::black.withAlpha(0.32f - static_cast<float>(sh) * 0.08f));
            g.fillEllipse(cx - rx * spread, cy - ry * (spread * 0.86f) + dropY,
                          rx * 2.0f * spread, ry * 2.0f * (spread * 0.86f));
        }

        // 2) Bottom machined aluminum flange + 3D front rim thickness band
        {
            juce::Path botRim;
            constexpr int arcSteps = 32;
            for (int s = 0; s <= arcSteps; ++s) {
                const float a = juce::MathConstants<float>::pi * (static_cast<float>(s) / static_cast<float>(arcSteps));
                const float px = cx + std::cos(a) * rx;
                const float py = cy + std::sin(a) * ry + flangeGap;
                if (s == 0) botRim.startNewSubPath(px, py);
                else botRim.lineTo(px, py);
            }
            for (int s = arcSteps; s >= 0; --s) {
                const float a = juce::MathConstants<float>::pi * (static_cast<float>(s) / static_cast<float>(arcSteps));
                const float px = cx + std::cos(a) * rx;
                const float py = cy + std::sin(a) * ry + flangeGap + 3.2f;
                botRim.lineTo(px, py);
            }
            botRim.closeSubPath();

            juce::ColourGradient rimGrad(juce::Colour(0xff2b313a), cx - rx, cy + flangeGap,
                                         juce::Colour(0xff232830), cx + rx, cy + flangeGap, false);
            rimGrad.addColour(0.24, juce::Colour(0xff9aa4b2));
            rimGrad.addColour(0.48, juce::Colour(0xff46505e));
            rimGrad.addColour(0.74, juce::Colour(0xffadb8c6));
            g.setGradientFill(rimGrad);
            g.fillPath(botRim);
        }

        // 3) Dark brown wound magnetic tape pack sandwiched between lower & upper flanges
        const float tapeRx = rx * juce::jlimit(0.50f, 0.88f, tapeFill);
        const float tapeRy = ry * juce::jlimit(0.50f, 0.88f, tapeFill);
        const auto packCol = tape.interpolatedWith(juce::Colour(0xff342217), 0.72f);
        {
            juce::Path packSide;
            constexpr int arcSteps = 28;
            for (int s = 0; s <= arcSteps; ++s) {
                const float a = juce::MathConstants<float>::pi * (static_cast<float>(s) / static_cast<float>(arcSteps));
                const float px = cx + std::cos(a) * tapeRx;
                const float py = cy + std::sin(a) * tapeRy;
                if (s == 0) packSide.startNewSubPath(px, py);
                else packSide.lineTo(px, py);
            }
            for (int s = arcSteps; s >= 0; --s) {
                const float a = juce::MathConstants<float>::pi * (static_cast<float>(s) / static_cast<float>(arcSteps));
                const float px = cx + std::cos(a) * tapeRx;
                const float py = cy + std::sin(a) * tapeRy + flangeGap;
                packSide.lineTo(px, py);
            }
            packSide.closeSubPath();
            g.setColour(packCol.darker(0.32f));
            g.fillPath(packSide);
        }

        // 4) Top flange 3D front bevelled thickness edge (~3 px bright silver-grey rim)
        {
            juce::Path topEdge;
            constexpr int arcSteps = 32;
            for (int s = 0; s <= arcSteps; ++s) {
                const float a = juce::MathConstants<float>::pi * (static_cast<float>(s) / static_cast<float>(arcSteps));
                const float px = cx + std::cos(a) * rx;
                const float py = cy + std::sin(a) * ry;
                if (s == 0) topEdge.startNewSubPath(px, py);
                else topEdge.lineTo(px, py);
            }
            for (int s = arcSteps; s >= 0; --s) {
                const float a = juce::MathConstants<float>::pi * (static_cast<float>(s) / static_cast<float>(arcSteps));
                const float px = cx + std::cos(a) * rx;
                const float py = cy + std::sin(a) * ry + 2.8f;
                topEdge.lineTo(px, py);
            }
            topEdge.closeSubPath();
            juce::ColourGradient edgeGrad(juce::Colour(0xff38404b), cx - rx, cy,
                                          juce::Colour(0xff2d343e), cx + rx, cy, false);
            edgeGrad.addColour(0.28, juce::Colour(0xffc9d3df));
            edgeGrad.addColour(0.55, juce::Colour(0xff677281));
            edgeGrad.addColour(0.80, juce::Colour(0xffd7e0ea));
            g.setGradientFill(edgeGrad);
            g.fillPath(topEdge);
        }

        // 5) Anisotropic brushed-aluminum conic butterfly sheen (36 radial wedges!)
        {
            juce::Graphics::ScopedSaveState clipState(g);
            juce::Path reelDisc;
            reelDisc.addEllipse(cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
            g.reduceClipRegion(reelDisc);

            constexpr int wedges = 144;
            constexpr float lightPhase = -0.62f; // Overhead studio softbox angle
            for (int w = 0; w < wedges; ++w) {
                const float a0 = static_cast<float>(w) * (juce::MathConstants<float>::twoPi / static_cast<float>(wedges));
                const float a1 = static_cast<float>(w + 1) * (juce::MathConstants<float>::twoPi / static_cast<float>(wedges)) + 0.008f;
                const float midA = 0.5f * (a0 + a1);

                // Two-lobe anisotropic brushed metal specular + soft directional top fill
                const float butterfly = 0.5f + 0.5f * std::cos(2.0f * (midA - lightPhase));
                const float topFill = 0.5f - 0.5f * std::sin(midA);
                const float lum = juce::jlimit(0.24f, 0.88f,
                                               0.28f + 0.44f * std::pow(butterfly, 1.35f) + 0.14f * topFill);
                const auto shade = juce::Colour::fromFloatRGBA(lum * 0.94f, lum * 0.97f, lum, 1.0f);

                juce::Path wedge;
                wedge.startNewSubPath(cx, cy);
                wedge.lineTo(cx + std::cos(a0) * (rx * 1.06f), cy + std::sin(a0) * (ry * 1.06f));
                wedge.lineTo(cx + std::cos(a1) * (rx * 1.06f), cy + std::sin(a1) * (ry * 1.06f));
                wedge.closeSubPath();
                g.setColour(shade);
                g.fillPath(wedge);
            }

            // Ultra-fine concentric CNC brushed-lathe micro-grooves
            for (int ring = 1; ring <= 14; ++ring) {
                const float frac = 0.34f + static_cast<float>(ring) * 0.044f;
                g.setColour((ring % 2 == 0 ? juce::Colours::white : juce::Colours::black)
                                .withAlpha(ring % 2 == 0 ? 0.06f : 0.08f));
                g.drawEllipse(cx - rx * frac, cy - ry * frac,
                              rx * 2.0f * frac, ry * 2.0f * frac, 0.65f);
            }
        }

        // 6) Three precision NAB cutout windows with bevelled metallic rims & visible wound tape
        for (int k = 0; k < 3; ++k) {
            const float a0 = rot + static_cast<float>(k) * (juce::MathConstants<float>::twoPi / 3.0f);
            const float a1 = a0 + 0.62f;
            const float innerFrac = 0.42f;
            const float outerFrac = 0.81f;

            juce::Path slot;
            constexpr int steps = 10;
            for (int s = 0; s <= steps; ++s) {
                const float a = a0 + (a1 - a0) * (static_cast<float>(s) / static_cast<float>(steps));
                const float px = cx + std::cos(a) * rx * outerFrac;
                const float py = cy + std::sin(a) * ry * outerFrac;
                if (s == 0) slot.startNewSubPath(px, py);
                else slot.lineTo(px, py);
            }
            for (int s = steps; s >= 0; --s) {
                const float a = a0 + (a1 - a0) * (static_cast<float>(s) / static_cast<float>(steps));
                const float px = cx + std::cos(a) * rx * innerFrac;
                const float py = cy + std::sin(a) * ry * innerFrac;
                slot.lineTo(px, py);
            }
            slot.closeSubPath();

            // Inside cutout: deep shadow bed + wound dark brown magnetic tape layers
            {
                juce::Graphics::ScopedSaveState slotClip(g);
                g.reduceClipRegion(slot);
                g.setColour(juce::Colour(0xff101419));
                g.fillPath(slot);
                g.setColour(packCol.darker(0.10f));
                g.fillEllipse(cx - tapeRx, cy - tapeRy + 2.0f, tapeRx * 2.0f, tapeRy * 2.0f);
                // Subtle concentric tape wind rings inside cutout
                for (int tr = 1; tr <= 4; ++tr) {
                    const float tf = 0.48f + static_cast<float>(tr) * 0.08f;
                    g.setColour(juce::Colour(0xff5a3d28).withAlpha(0.28f));
                    g.drawEllipse(cx - rx * tf, cy - ry * tf + 2.0f,
                                  rx * 2.0f * tf, ry * 2.0f * tf, 0.8f);
                }
                // Inner cutout wall cast shadow
                g.setColour(juce::Colours::black.withAlpha(0.55f));
                g.strokePath(slot, juce::PathStrokeType(2.4f));
            }

            // Crisp metallic catch-light along cutout edge
            g.setColour(juce::Colours::white.withAlpha(0.32f));
            g.strokePath(slot, juce::PathStrokeType(0.85f));
        }

        // 7) Outer machined specular chamfer rim
        g.setColour(juce::Colours::white.withAlpha(0.52f));
        g.drawEllipse(cx - rx + 0.5f, cy - ry + 0.5f, rx * 2.0f - 1.0f, ry * 2.0f - 1.0f, 1.0f);

        // 8) Sculpted NAB clamp collar + 3 precision screws + machined chrome spindle
        const float hubRx = rx * 0.29f;
        const float hubRy = ry * 0.29f;
        g.setColour(juce::Colours::black.withAlpha(0.50f));
        g.fillEllipse(cx - hubRx * 1.14f, cy - hubRy * 1.14f + 1.5f,
                      hubRx * 2.28f, hubRy * 2.28f);

        juce::ColourGradient hubGrad(juce::Colour(0xffc0cad6), cx - hubRx, cy - hubRy,
                                     juce::Colour(0xff38404b), cx + hubRx, cy + hubRy, false);
        hubGrad.addColour(0.5, juce::Colour(0xff7d8896));
        g.setGradientFill(hubGrad);
        g.fillEllipse(cx - hubRx, cy - hubRy, hubRx * 2.0f, hubRy * 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.40f));
        g.drawEllipse(cx - hubRx, cy - hubRy, hubRx * 2.0f, hubRy * 2.0f, 0.85f);

        // 3 tiny rotating clamp screws
        for (int sc = 0; sc < 3; ++sc) {
            const float sa = rot + 0.35f + static_cast<float>(sc) * (juce::MathConstants<float>::twoPi / 3.0f);
            const float sx = cx + std::cos(sa) * hubRx * 0.68f;
            const float sy = cy + std::sin(sa) * hubRy * 0.68f;
            g.setColour(juce::Colour(0xff1e242c));
            g.fillEllipse(sx - 1.6f, sy - 1.2f, 3.2f, 2.4f);
        }

        // Recessed spindle socket + vertical chrome spindle post
        g.setColour(juce::Colour(0xff141920));
        g.fillEllipse(cx - hubRx * 0.38f, cy - hubRy * 0.38f, hubRx * 0.76f, hubRy * 0.76f);

        const float postW = juce::jmax(4.5f, rx * 0.082f);
        const float postH = juce::jmax(9.0f, ry * 0.34f);
        juce::ColourGradient postGrad(juce::Colour(0xff424b57), cx - postW * 0.5f, cy,
                                      juce::Colour(0xffedf2f7), cx - postW * 0.05f, cy, false);
        postGrad.addColour(0.88, juce::Colour(0xff38404c));
        g.setGradientFill(postGrad);
        g.fillRoundedRectangle(cx - postW * 0.5f, cy - postH, postW, postH, 1.8f);
        g.setColour(juce::Colour(0xffdfe6ef));
        g.fillEllipse(cx - postW * 0.5f, cy - postH - postW * 0.22f, postW, postW * 0.45f);
    };

    // Draw both horizontal studio reels
    drawAnisotropicReel(leftX, deckY, angle, 0.78f - 0.05f * level);
    drawAnisotropicReel(rightX, deckY, angle * 1.03f + 0.85f, 0.70f + 0.05f * level);

    // 2. Magnetic tape ribbon, 4 machined chrome guide rollers & bevelled 3D headblock
    const float rollerY = deckY + ry * 0.90f;
    const float headY = deckY + ry * 0.64f;
    const float headW = juce::jmax(52.0f, rx * 0.88f);
    const float headH = juce::jmax(22.0f, ry * 0.52f);
    const float outerRollDx = rx * 0.96f;
    const float innerRollDx = headW * 0.5f + rx * 0.16f;
    const float jitterY = flutter * 1.4f;

    // Dark magnetic tape ribbon with subtle top metallic sheen
    juce::Path tapeRibbonPath;
    tapeRibbonPath.startNewSubPath(leftX - rx * 0.72f, deckY + ry * 0.56f);
    tapeRibbonPath.lineTo(width * 0.5f - outerRollDx, rollerY + jitterY);
    tapeRibbonPath.lineTo(width * 0.5f - innerRollDx, headY + headH * 0.54f);
    tapeRibbonPath.lineTo(width * 0.5f + innerRollDx, headY + headH * 0.54f);
    tapeRibbonPath.lineTo(width * 0.5f + outerRollDx, rollerY - jitterY);
    tapeRibbonPath.lineTo(rightX + rx * 0.72f, deckY + ry * 0.56f);

    g.setColour(juce::Colours::black.withAlpha(0.65f));
    g.strokePath(tapeRibbonPath, juce::PathStrokeType(juce::jmax(5.5f, headH * 0.28f),
                                              juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
    g.setColour(tape.interpolatedWith(juce::Colour(0xff4c3322), 0.65f));
    g.strokePath(tapeRibbonPath, juce::PathStrokeType(juce::jmax(3.6f, headH * 0.19f),
                                              juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0xff8a654a).withAlpha(0.35f));
    g.strokePath(tapeRibbonPath, juce::PathStrokeType(1.0f));

    // Machined chrome cylindrical tension & guide rollers
    const auto drawChromeRoller = [&](float gx, float gy) {
        const float rw = juce::jmax(9.0f, rx * 0.135f);
        const float rh = juce::jmax(15.0f, ry * 0.38f);
        // Contact shadow
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillEllipse(gx - rw * 0.75f, gy + rh * 0.28f, rw * 1.50f, rw * 0.68f);
        // Metallic cylinder body
        juce::ColourGradient rg(juce::Colour(0xff3c4450), gx - rw * 0.5f, gy,
                                juce::Colour(0xffedf3fa), gx - rw * 0.10f, gy, false);
        rg.addColour(0.62, juce::Colour(0xff6b7685));
        rg.addColour(0.92, juce::Colour(0xff343c46));
        g.setGradientFill(rg);
        g.fillRoundedRectangle(gx - rw * 0.5f, gy - rh * 0.58f, rw, rh, 2.2f);
        // Polished top cap + recessed center axle
        juce::ColourGradient capG(juce::Colour(0xffe2e8f0), gx - rw * 0.4f, gy - rh * 0.58f,
                                  juce::Colour(0xff6c7685), gx + rw * 0.4f, gy - rh * 0.58f, false);
        g.setGradientFill(capG);
        g.fillEllipse(gx - rw * 0.5f, gy - rh * 0.58f - rw * 0.22f, rw, rw * 0.46f);
        g.setColour(juce::Colour(0xff232931));
        g.fillEllipse(gx - rw * 0.18f, gy - rh * 0.58f - rw * 0.08f, rw * 0.36f, rw * 0.18f);
    };
    drawChromeRoller(width * 0.5f - outerRollDx, rollerY);
    drawChromeRoller(width * 0.5f - innerRollDx, headY + headH * 0.42f);
    drawChromeRoller(width * 0.5f + innerRollDx, headY + headH * 0.42f);
    drawChromeRoller(width * 0.5f + outerRollDx, rollerY);

    // 3D Sculpted brushed-steel central headblock bridge (perspective top cap + front housing)
    {
        const auto headRect = juce::Rectangle<float>(
            width * 0.5f - headW * 0.5f, headY - headH * 0.26f, headW, headH);
        // Soft ground shadow under headblock
        g.setColour(juce::Colours::black.withAlpha(0.62f));
        g.fillRoundedRectangle(headRect.translated(0.0f, 4.5f).expanded(3.0f, 1.0f), 5.0f);

        // Angled top bevelled metal deck plate
        const float topH = headH * 0.40f;
        juce::Path topPlate;
        topPlate.startNewSubPath(headRect.getX() + 5.0f, headRect.getY());
        topPlate.lineTo(headRect.getRight() - 5.0f, headRect.getY());
        topPlate.lineTo(headRect.getRight(), headRect.getY() + topH);
        topPlate.lineTo(headRect.getX(), headRect.getY() + topH);
        topPlate.closeSubPath();
        juce::ColourGradient topGrad(juce::Colour(0xffdce3ec), headRect.getX(), headRect.getY(),
                                     juce::Colour(0xff9aa5b5), headRect.getRight(), headRect.getY() + topH, false);
        g.setGradientFill(topGrad);
        g.fillPath(topPlate);

        // Vertical machined front face
        const auto frontFace = headRect.withTrimmedTop(topH - 1.0f);
        juce::ColourGradient frontGrad(juce::Colour(0xff8e99a8), frontFace.getX(), frontFace.getY(),
                                       juce::Colour(0xff3d4653), frontFace.getX(), frontFace.getBottom(), false);
        g.setGradientFill(frontGrad);
        g.fillRoundedRectangle(frontFace, 3.0f);

        // Crisp specular ridge where top plane meets front plane
        g.setColour(juce::Colours::white.withAlpha(0.65f));
        g.drawHorizontalLine(juce::roundToInt(headRect.getY() + topH),
                             headRect.getX() + 1.0f, headRect.getRight() - 1.0f);

        // Dark magnetic head recess + 3 glossy steel pole pieces
        const auto aperture = frontFace.reduced(6.0f, 2.5f);
        g.setColour(juce::Colour(0xff0f1318));
        g.fillRoundedRectangle(aperture, 2.0f);
        const float poleW = aperture.getWidth() * 0.21f;
        for (int hIdx = -1; hIdx <= 1; ++hIdx) {
            const float hx = aperture.getCentreX() + static_cast<float>(hIdx) * (poleW * 1.38f);
            juce::ColourGradient pg(juce::Colour(0xff485260), hx - poleW * 0.5f, aperture.getY(),
                                    juce::Colour(0xffe0e7f0), hx, aperture.getY(), false);
            pg.addColour(0.95, juce::Colour(0xff424b57));
            g.setGradientFill(pg);
            g.fillRoundedRectangle(hx - poleW * 0.45f, aperture.getY() + 1.5f,
                                   poleW * 0.90f, aperture.getHeight() - 3.0f, 1.5f);
        }

        // Precision micro-screws on top corners
        g.setColour(juce::Colour(0xff2a313b));
        g.fillEllipse(headRect.getX() + 7.5f, headRect.getY() + 2.8f, 3.0f, 2.4f);
        g.fillEllipse(headRect.getRight() - 10.5f, headRect.getY() + 2.8f, 3.0f, 2.4f);
        g.setColour(juce::Colours::white.withAlpha(0.28f));
        g.drawRoundedRectangle(headRect.reduced(0.5f), 4.0f, 0.85f);
    }
    } // end procedural fallback

    // 3. Integrated Studio HUD Strip inside bottom of the deck (quiet translucent capsules, tracked tabular sans)
    if (showHud) {
        const float pillH = 22.0f;
        const float pillY = height - pillH - 4.0f;
        const auto pillBg = isLightBg ? juce::Colour(0xdde8edf3) : juce::Colour(0x70070a0f);
        const auto pillBorder = isLightBg ? juce::Colour(0x554b5563) : juce::Colours::white.withAlpha(0.08f);
        const auto textPrimary = isLightBg ? juce::Colour(0xff1e242c) : juce::Colour(0xffcfd8e3);
        const auto textMuted = isLightBg ? juce::Colour(0xff4b5563) : juce::Colour(0xff7f8ea3);
        const auto oddAmber = isLightBg ? juce::Colour(0xff9a5200) : juce::Colour(0xfff59e0b);
        const auto evenInk = j37panel::readableAccentInk(highlight, ! isLightBg);
        auto hudFont = j37panel::numericFont(10.5f, juce::Font::bold);
        hudFont.setExtraKerningFactor(0.05f);

        // Left pill: snugly fits "PLAYING · 15 IPS · J37 · 120 BPM" with zero empty trailing space
        const float measuredLeftW = juce::GlyphArrangement::getStringWidth(hudFont, hudTransportSummary) + 24.0f;
        const float leftPillW = juce::jlimit(96.0f, juce::jmin(width * 0.46f, 260.0f), measuredLeftW);
        const auto leftPill = juce::Rectangle<float>(8.0f, pillY, leftPillW, pillH);
        g.setColour(pillBg);
        g.fillRoundedRectangle(leftPill, 5.0f);
        g.setColour(pillBorder);
        g.drawRoundedRectangle(leftPill, 5.0f, 1.0f);
        g.setColour(textPrimary.withAlpha(0.92f));
        g.setFont(hudFont);
        g.drawText(hudTransportSummary, leftPill.reduced(10.0f, 0.0f).toNearestInt(),
                   juce::Justification::centred, true);

        // Right pill: EVEN 1.8% [====|====] ODD 0.4%
        const float rightPillW = juce::jmin(width * 0.44f, 260.0f);
        const auto rightPill = juce::Rectangle<float>(width - rightPillW - 8.0f, pillY, rightPillW, pillH);
        g.setColour(pillBg);
        g.fillRoundedRectangle(rightPill, 5.0f);
        g.setColour(pillBorder);
        g.drawRoundedRectangle(rightPill, 5.0f, 1.0f);

        g.setFont(hudFont);

        const juce::String evenText = "EVEN " + juce::String(hudEvenPercent, 1) + "%";
        const juce::String oddText = "ODD " + juce::String(hudOddPercent, 1) + "%";
        const float evenLabelW = juce::jmin(rightPillW * 0.48f,
                                            juce::GlyphArrangement::getStringWidth(hudFont, evenText) + 12.0f);
        const float oddLabelW = juce::jmin(rightPillW * 0.48f,
                                           juce::GlyphArrangement::getStringWidth(hudFont, oddText) + 12.0f);
        const auto evenRect = rightPill.withWidth(evenLabelW).withTrimmedLeft(8.0f);
        const auto oddRect = rightPill.withTrimmedLeft(rightPillW - oddLabelW).withTrimmedRight(8.0f);

        g.setColour(evenInk);
        g.drawText(evenText, evenRect.toNearestInt(), juce::Justification::centredLeft, true);

        g.setColour(oddAmber);
        g.drawText(oddText, oddRect.toNearestInt(), juce::Justification::centredRight, true);

        // Split harmonic balance meter bar between EVEN and ODD (only when space >= 24 px)
        const float barX = rightPill.getX() + evenLabelW + 4.0f;
        const float barW = rightPillW - evenLabelW - oddLabelW - 8.0f;
        if (barW >= 24.0f) {
            const auto barTrack = juce::Rectangle<float>(barX, pillY + 8.5f, barW, 4.0f);
            g.setColour(textMuted.withAlpha(0.28f));
            g.fillRoundedRectangle(barTrack, 2.0f);

            const float midX = barTrack.getCentreX();
            const float halfW = barTrack.getWidth() * 0.5f;
            const float evenNorm = juce::jlimit(0.0f, 1.0f, hudEvenPercent / 10.0f);
            const float oddNorm = juce::jlimit(0.0f, 1.0f, hudOddPercent / 10.0f);

            if (evenNorm > 0.01f) {
                const float ew = juce::jmax(4.0f, halfW * evenNorm);
                g.setColour(evenInk);
                g.fillRoundedRectangle(midX - ew, barTrack.getY(), ew, barTrack.getHeight(), 2.0f);
            }
            if (oddNorm > 0.01f) {
                const float ow = juce::jmax(4.0f, halfW * oddNorm);
                g.setColour(oddAmber);
                g.fillRoundedRectangle(midX, barTrack.getY(), ow, barTrack.getHeight(), 2.0f);
            }
            g.setColour(textPrimary.withAlpha(0.78f));
            g.fillRect(midX - 0.75f, barTrack.getY() - 1.5f, 1.5f, barTrack.getHeight() + 3.0f);
        }
    }

    // Subtle bottom hairline separator above the rotary knob deck (no rectangular box around the hero art!)
    const auto sepInk = isLightBg ? juce::Colour(0x304b5563)
                                  : juce::Colours::white.withAlpha(0.06f + 0.03f * peak);
    if (! drewHeroArt) {
        g.setColour(sepInk);
        g.drawRoundedRectangle(deckBounds.reduced(0.5f), 8.0f, 1.0f);
    } else {
        g.setColour(sepInk);
        g.drawHorizontalLine(juce::roundToInt(height - 0.5f), 8.0f, width - 8.0f);
    }

    // Direct-manipulation hover glow & floating hint/value pill (only visible while interacting)
    if (drewHeroArt && (hoveredZone >= 0 || draggingDeck || spindownPressed)) {
        namespace hw = j37::hw3d;
        const auto dst = computeDeckArtRect();
        if (hoveredZone >= 0 && hoveredZone < 5) {
            const auto kp = hw::kTapeKeyLeds[static_cast<std::size_t>(hoveredZone)];
            const float kx = dst.getX() + kp.x * dst.getWidth();
            const float ky = dst.getY() + kp.y * dst.getHeight();
            const float kr = juce::jmax(10.0f, dst.getWidth() * 0.020f);
            g.setColour(highlight.withAlpha(0.55f));
            g.drawEllipse(kx - kr, ky - kr, kr * 2.0f, kr * 2.0f, 1.6f);
        } else if (hoveredZone == 6) {
            const auto pwrRect = juce::Rectangle<float>(
                dst.getX() + 0.676f * dst.getWidth(),
                dst.getY() + 0.708f * dst.getHeight(),
                0.052f * dst.getWidth(),
                0.127f * dst.getHeight());
            g.setColour((hwState.bypassed ? juce::Colour(0xff34d399) : highlight).withAlpha(0.72f));
            g.drawRoundedRectangle(pwrRect, 6.0f, 1.5f);
        } else if (hoveredZone == 5 && ! draggingDeck) {
            const auto reelDst = juce::Rectangle<float>(
                dst.getX() + hw::kTapeReelCrop.u0 * dst.getWidth(),
                dst.getY() + hw::kTapeReelCrop.v0 * dst.getHeight(),
                (hw::kTapeReelCrop.u1 - hw::kTapeReelCrop.u0) * dst.getWidth(),
                (hw::kTapeReelCrop.v1 - hw::kTapeReelCrop.v0) * dst.getHeight());
            g.setColour(highlight.withAlpha(0.28f));
            g.drawRoundedRectangle(reelDst.reduced(4.0f), 10.0f, 1.25f);
        }

        if (liveOverlayText.isNotEmpty()) {
            auto hintFont = j37panel::numericFont(9.5f, juce::Font::bold);
            hintFont.setExtraKerningFactor(0.04f);
            g.setFont(hintFont);
            const float tw = juce::GlyphArrangement::getStringWidth(hintFont, liveOverlayText);
            const float pw = juce::jmin(width - 24.0f, tw + 18.0f);
            const auto pill = juce::Rectangle<float>(width * 0.5f - pw * 0.5f, 6.0f, pw, 18.0f);
            g.setColour(isLightBg ? background.withAlpha(0.94f) : juce::Colour(0xd8070a10));
            g.fillRoundedRectangle(pill, 5.0f);
            g.setColour(highlight.withAlpha(draggingDeck ? 0.85f : 0.48f));
            g.drawRoundedRectangle(pill, 5.0f, 1.0f);
            g.setColour(isLightBg ? juce::Colour(0xff111827) : juce::Colours::white.withAlpha(0.94f));
            g.drawText(liveOverlayText, pill.toNearestInt(), juce::Justification::centred, true);
        }
    }
}

juce::Rectangle<float> TapeScene::computeDeckArtRect() const noexcept {
    namespace hw = j37::hw3d;
    const auto width = static_cast<float>(getWidth());
    const auto height = static_cast<float>(getHeight());
    const bool showHud = height >= 112.0f && width >= 340.0f;
    const float hudReserve = showHud ? 28.0f : 4.0f;
    const float stageH = height - hudReserve;
    const auto stageBox = juce::Rectangle<float>(2.0f, 0.0f,
                                                 juce::jmax(64.0f, width - 4.0f),
                                                 juce::jmax(44.0f, stageH + 8.0f));
    const float tileAspect = static_cast<float>(hw::kTapeTileW) / static_cast<float>(hw::kTapeTileH);
    float dw = stageBox.getWidth();
    float dh = dw / tileAspect;
    if (dh > stageBox.getHeight()) {
        dh = stageBox.getHeight();
        dw = dh * tileAspect;
    }
    return { stageBox.getCentreX() - dw * 0.5f, stageBox.getCentreY() - dh * 0.5f, dw, dh };
}

int TapeScene::hitTestDeckZone(juce::Point<float> pos) const noexcept {
    namespace hw = j37::hw3d;
    const auto dst = computeDeckArtRect();
    if (dst.isEmpty())
        return -1;

    const float keyRad = juce::jmax(11.0f, dst.getWidth() * 0.022f);
    for (int i = 0; i < 5; ++i) {
        const auto kp = hw::kTapeKeyLeds[static_cast<std::size_t>(i)];
        const juce::Point<float> center(dst.getX() + kp.x * dst.getWidth(),
                                        dst.getY() + kp.y * dst.getHeight());
        if (pos.getDistanceFrom(center) <= keyRad)
            return i;
    }

    const auto pwrRect = juce::Rectangle<float>(
        dst.getX() + 0.676f * dst.getWidth(),
        dst.getY() + 0.708f * dst.getHeight(),
        0.052f * dst.getWidth(),
        0.127f * dst.getHeight());
    if (pwrRect.contains(pos))
        return 6;

    const auto reelDst = juce::Rectangle<float>(
        dst.getX() + hw::kTapeReelCrop.u0 * dst.getWidth(),
        dst.getY() + hw::kTapeReelCrop.v0 * dst.getHeight(),
        (hw::kTapeReelCrop.u1 - hw::kTapeReelCrop.u0) * dst.getWidth(),
        (hw::kTapeReelCrop.v1 - hw::kTapeReelCrop.v0) * dst.getHeight());
    if (reelDst.contains(pos))
        return 5;

    return -1;
}

void TapeScene::endReelDrag() {
    if (draggingDeck && dragMoved) {
        if (onEndGesture) {
            onEndGesture("drive");
            onEndGesture("bias");
        }
    }
    draggingDeck = false;
    dragMoved = false;
}

void TapeScene::mouseMove(const juce::MouseEvent& event) {
    if (draggingDeck || spindownPressed)
        return;
    const int zone = hitTestDeckZone(event.position);
    if (zone != hoveredZone) {
        hoveredZone = zone;
        static constexpr const char* kZoneLabels[7] {
            "STOP", "PLAY", "START", "HOLD: SPINDOWN", "CLICK: TAPE SPEED",
            "CLICK: SWAP REELS  \xc2\xb7  DRAG: DRIVE / BIAS",
            "POWER: ON / OFF"
        };
        if (zone >= 0 && zone < 7) {
            liveOverlayText = (zone == 6)
                                  ? juce::String::fromUTF8(hwState.bypassed ? "POWER: OFF \xe2\x86\x92 ON"
                                                                            : "POWER: ON \xe2\x86\x92 OFF")
                                  : juce::String::fromUTF8(kZoneLabels[zone]);
            setMouseCursor(zone == 5 ? juce::MouseCursor::DraggingHandCursor
                                     : juce::MouseCursor::PointingHandCursor);
        } else {
            liveOverlayText = {};
            setMouseCursor(juce::MouseCursor::NormalCursor);
        }
        repaint();
    }
}

void TapeScene::mouseExit(const juce::MouseEvent&) {
    if (draggingDeck || spindownPressed)
        return;
    if (hoveredZone >= 0 || liveOverlayText.isNotEmpty()) {
        hoveredZone = -1;
        liveOverlayText = {};
        setMouseCursor(juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void TapeScene::mouseDown(const juce::MouseEvent& event) {
    endReelDrag();
    const int zone = hitTestDeckZone(event.position);
    hoveredZone = zone;
    if (zone >= 0 && zone <= 2) {
        if (onTransportSelect)
            onTransportSelect(zone);
        liveOverlayText = (zone == 0 ? "STOP" : (zone == 1 ? "PLAY" : "START"));
        repaint();
        return;
    }
    if (zone == 3) {
        spindownPressed = true;
        if (onSpindownHold)
            onSpindownHold(true);
        liveOverlayText = "SPINDOWN";
        repaint();
        return;
    }
    if (zone == 4) {
        const int nextSpeed = (hwState.speedIndex + (event.mods.isPopupMenu() ? 2 : 1)) % 3;
        if (onBeginGesture) onBeginGesture("speed");
        if (onSetParam) onSetParam("speed", static_cast<float>(nextSpeed));
        if (onEndGesture) onEndGesture("speed");
        static constexpr const char* kSpd[3] { "7.5 IPS", "15 IPS", "30 IPS" };
        liveOverlayText = juce::String("SPEED ") + kSpd[nextSpeed];
        repaint();
        return;
    }
    if (zone == 6) {
        if (onToggleBypass)
            onToggleBypass();
        liveOverlayText = hwState.bypassed ? "POWER: OFF" : "POWER: ON";
        repaint();
        return;
    }
    if (zone == 5) {
        draggingDeck = true;
        dragMoved = false;
        dragStartPt = event.position;
        dragStartDrive = hwState.drive;
        dragStartBias = hwState.bias;
        repaint();
    }
}

void TapeScene::mouseDrag(const juce::MouseEvent& event) {
    if (! draggingDeck)
        return;
    if (! dragMoved) {
        if (event.position.getDistanceFrom(dragStartPt) <= 8.0f)
            return;
        dragMoved = true;
        if (onBeginGesture) {
            onBeginGesture("drive");
            onBeginGesture("bias");
        }
    }
    const float fine = event.mods.isShiftDown() ? 0.25f : 1.0f;
    const float nextDrive = juce::jlimit(0.0f, 1.0f,
                                         dragStartDrive + ((dragStartPt.y - event.position.y) / 140.0f) * fine);
    const float nextBias = juce::jlimit(0.0f, 1.0f,
                                        dragStartBias + ((event.position.x - dragStartPt.x) / 180.0f) * fine);
    if (onSetParam) {
        onSetParam("drive", nextDrive);
        onSetParam("bias", nextBias);
    }
    liveOverlayText = "DRIVE " + juce::String(juce::roundToInt(nextDrive * 100.0f))
                      + juce::String::fromUTF8("%  \xc2\xb7  BIAS ")
                      + juce::String(juce::roundToInt(nextBias * 100.0f)) + "%";
    repaint();
}

void TapeScene::mouseUp(const juce::MouseEvent& event) {
    if (spindownPressed) {
        spindownPressed = false;
        if (onSpindownHold)
            onSpindownHold(false);
    }
    const bool wasReelClick = draggingDeck && ! dragMoved;
    endReelDrag();
    if (wasReelClick) {
        const int delta = event.mods.isPopupMenu() ? -1 : 1;
        const int nextTape = ((hwState.tapeType + delta) % 12 + 12) % 12;
        if (onBeginGesture) onBeginGesture("tape_type");
        if (onSetParam) onSetParam("tape_type", static_cast<float>(nextTape));
        if (onEndGesture) onEndGesture("tape_type");
        liveOverlayText = "REEL / TAPE #" + juce::String(nextTape + 1);
    }
    hoveredZone = hitTestDeckZone(event.position);
    if (hoveredZone < 0)
        liveOverlayText = {};
    repaint();
}

void TapeScene::mouseDoubleClick(const juce::MouseEvent&) {
    // Double-clicking the tape reels rapidly cycles tape stocks; do not reset drive/bias.
}

void TapeScene::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) {
    if (std::abs(wheel.deltaY) < 1.0e-4f || hitTestDeckZone(event.position) != 5)
        return;
    const float dir = wheel.deltaY > 0.0f ? 1.0f : -1.0f;
    const float fine = event.mods.isShiftDown() ? 0.25f : 1.0f;
    const float nextFlux = juce::jlimit(0.0f, 1.0f, hwState.flux + dir * 0.04f * fine);
    if (onBeginGesture) onBeginGesture("flux");
    if (onSetParam) onSetParam("flux", nextFlux);
    if (onEndGesture) onEndGesture("flux");
    liveOverlayText = "FLUX " + juce::String(juce::roundToInt(nextFlux * 100.0f)) + "%";
    repaint();
}

void TapeScene::resized() {
    repaint();

    if (openGLContext.isAttached())
        openGLContext.triggerRepaint();
}

bool TapeScene::isSceneLive() const noexcept {
    return sceneEnabled && programLinked.load() != 0 && openGLContext.isAttached();
}

int TapeScene::controlIndexAt(juce::Point<int> position) const {
    const auto width = getWidth();
    const auto height = getHeight();

    if (width <= 0 || height <= 0 || !isSceneLive())
        return -1;

    // The camera, rebuilt here from the same constants renderOpenGL() uses. This
    // is deliberately a second computation rather than a matrix kept from the
    // last frame: that matrix would be written on the render thread and read on
    // the message thread, which is a data race for the sake of saving one
    // perspective divide per click.
    const auto aspect = static_cast<float>(width) / static_cast<float>(height);
    const auto halfFovTangent =
        std::tan(cameraFieldOfViewDegrees * juce::MathConstants<float>::pi / 360.0f);
    const auto requiredHalfHeight = std::max(sceneHalfHeight, sceneHalfWidth / aspect);
    const auto cameraDistance = requiredHalfHeight / halfFovTangent + sceneHalfDepth;

    const auto projection =
        glm::perspective(cameraFieldOfViewDegrees * juce::MathConstants<float>::pi / 180.0f, aspect,
                         std::max(0.05f, cameraDistance - 1.2f), cameraDistance + 1.2f);

    const auto viewProjection =
        projection * glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, -cameraDistance});

    const auto scene = glm::rotate(glm::mat4(1.0f), cameraPitchRadians, {1.0f, 0.0f, 0.0f}) *
                       glm::rotate(glm::mat4(1.0f), cameraYawRadians, {0.0f, 1.0f, 0.0f});

    // Where the click is, in the normalised device coordinates the projection
    // works in: x to the right, y UP, both -1 at the edge and +1 at the other.
    const auto ndcX = 2.0f * static_cast<float>(position.x) / static_cast<float>(width) - 1.0f;
    const auto ndcY = 1.0f - 2.0f * static_cast<float>(position.y) / static_cast<float>(height);

    // A ray through the click, built from the inverse projection. Check the
    // transform before inversion so a degenerate matrix cannot introduce NaNs.
    const auto determinant = glm::determinant(viewProjection);
    if (!std::isfinite(determinant) || std::abs(determinant) < 1.0e-8f)
        return -1;

    const auto inverse = glm::inverse(viewProjection);

    const auto nearPoint = inverse * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    const auto farPoint = inverse * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);

    if (std::abs(nearPoint.w) < 1.0e-6f || std::abs(farPoint.w) < 1.0e-6f)
        return -1;

    const auto rayOrigin = glm::vec3(nearPoint) / nearPoint.w;
    const auto rayEnd = glm::vec3(farPoint) / farPoint.w;
    const auto rayDelta = rayEnd - rayOrigin;
    const auto rayLengthSquared = glm::dot(rayDelta, rayDelta);
    if (!std::isfinite(rayLengthSquared) || rayLengthSquared < 1.0e-12f)
        return -1;
    const auto rayDirection = rayDelta / std::sqrt(rayLengthSquared);

    // The face's plane, in world space: its point is the bank's centre pushed
    // out to its front, and its normal is the scene's own z turned by the two
    // camera rotations.
    const auto planePoint = glm::vec3(scene * glm::vec4(0.0f, 0.0f, bankFaceZ, 1.0f));
    const auto normalVector = glm::vec3(scene * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f));
    const auto normalLengthSquared = glm::dot(normalVector, normalVector);
    if (!std::isfinite(normalLengthSquared) || normalLengthSquared < 1.0e-12f)
        return -1;
    const auto planeNormal = normalVector / std::sqrt(normalLengthSquared);

    const auto denominator = glm::dot(rayDirection, planeNormal);

    // Parallel to the face, or leaving it: no hit either way. The epsilon is a
    // reciprocal rather than a zero so a ray that grazes the plane at a very
    // shallow angle cannot blow the intersection out to infinity.
    if (std::abs(denominator) < 1.0e-4f)
        return -1;

    const auto distance = glm::dot(planePoint - rayOrigin, planeNormal) / denominator;

    if (distance <= 0.0f)
        return -1;

    const auto hit = rayOrigin + rayDirection * distance;

    // Into the bank's own frame, where a placement's x is what it was written as.
    const auto bankTransform = scene * glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, bankCentreZ});
    const auto bankDeterminant = glm::determinant(bankTransform);
    if (!std::isfinite(bankDeterminant) || std::abs(bankDeterminant) < 1.0e-8f)
        return -1;

    const auto local = glm::vec3(glm::inverse(bankTransform) * glm::vec4(hit, 1.0f));

    // The nearest control whose own footprint contains the point. A knob is a
    // disc and a key is a rectangle, but both are tested as a box of their own
    // half-extents - which is what a control's clickable area IS: nobody aims at
    // the rim of a knob, they aim at the knob.
    auto best = -1;
    auto bestDistance = std::numeric_limits<float>::max();

    for (std::size_t i = 0; i < controlPlacements.size(); ++i) {
        const auto &placement = controlPlacements[i];
        const auto halfWidth = placement.isKey ? bankKeyHalfX : bankKnobRadius;
        const auto halfHeight = placement.isKey ? bankKeyHalfY : bankKnobRadius;

        const auto offsetX = std::abs(local.x - placement.x);
        const auto offsetY = std::abs(local.y);

        if (offsetX > halfWidth || offsetY > halfHeight)
            continue;

        // A ray can cross two controls' boxes at a shallow angle; the one it
        // crosses first is the one the user sees, so the nearer wins.
        const auto squared = offsetX * offsetX + offsetY * offsetY;

        if (squared < bestDistance) {
            bestDistance = squared;
            best = static_cast<int> (i);
        }
    }

    return best;
}

float TapeScene::getControlValue(int controlIndex) const noexcept {
    if (controlIndex < 0 || controlIndex >= bankKnobCount)
        return 0.5f;

    return knobValues[static_cast<std::size_t>(controlIndex)].load(std::memory_order_relaxed);
}

//==============================================================================
//  Geometry
//==============================================================================
TapeScene::Geometry TapeScene::buildReel() {
    Geometry geometry;

    constexpr int segments = 40;

    // The reel is modelled at radius 1.0 and scaled to its own size afterwards,
    // so one mesh describes both reels and every number below is a fraction of
    // the reel rather than a length in the scene.
    constexpr float flangeHalfHeight = 0.045f;
    constexpr float hubRadius = 0.22f;
    constexpr float hubCentreZ = 0.130f;
    constexpr float hubHalfHeight = 0.095f;

    addDisc(geometry, {0.0f, 0.0f, 0.0f}, 1.0f, flangeHalfHeight, segments);

    // The boss. Its lower half is sunk into the flange so the two never end up
    // with coplanar faces fighting over the same pixels.
    addDisc(geometry, {0.0f, 0.0f, hubCentreZ}, hubRadius, hubHalfHeight, segments / 2);

    // Three spokes, because a bare disc does not read as spinning. They sit
    // clear above the pack, so the one part of the reel a user can count turns
    // on is the one part that is never buried in tape.
    for (int spoke = 0; spoke < 3; ++spoke) {
        const auto angle = juce::MathConstants<float>::twoPi * static_cast<float>(spoke) / 3.0f;
        addSpoke(geometry, angle);
    }

    return geometry;
}

TapeScene::Geometry TapeScene::buildTapePack() {
    Geometry geometry;
    auto& indices = geometry.indices;

    constexpr int segments = 48;

    // A vertex here stores (direction, fraction, height): the direction says
    // which way round the reel it faces, the fraction how far out through the
    // pack it sits. The shader turns those into a radius between uPackInner and
    // uPackOuter, so the tape visibly leaves one reel and piles onto the other.
    struct Ring {
        juce::uint32 top[64]{};
        juce::uint32 bottom[64]{};
    };

    Ring inner, outer;

    for (int i = 0; i < segments; ++i) {
        const auto angle = juce::MathConstants<float>::twoPi * static_cast<float>(i) /
                           static_cast<float>(segments);
        const glm::vec2 direction{std::cos(angle), std::sin(angle)};

        inner.top[i] = addVertexReturningIndex(geometry, {direction.x, direction.y, 0.0f},
                                               {0.0f, 0.0f, 1.0f}, packHalfThickness);
        inner.bottom[i] = addVertexReturningIndex(geometry, {direction.x, direction.y, 0.0f},
                                                  {0.0f, 0.0f, -1.0f}, -packHalfThickness);
        outer.top[i] = addVertexReturningIndex(geometry, {direction.x, direction.y, 1.0f},
                                               {0.0f, 0.0f, 1.0f}, packHalfThickness);
        outer.bottom[i] = addVertexReturningIndex(geometry, {direction.x, direction.y, 1.0f},
                                                  {0.0f, 0.0f, -1.0f}, -packHalfThickness);
    }

    for (int i = 0; i < segments; ++i) {
        const auto next = (i + 1) % segments;

        addQuad(indices, inner.top[i], outer.top[i], outer.top[next], inner.top[next]);
        addQuad(indices, inner.bottom[i], inner.bottom[next], outer.bottom[next], outer.bottom[i]);
    }

    // The two rims, which is what gives the pack an edge instead of leaving it a
    // sheet of paper. The wall vertices carry the same fraction as the face they
    // belong to, so they follow the radius when the shader moves it.
    for (int i = 0; i < segments; ++i) {
        const auto angle = juce::MathConstants<float>::twoPi * static_cast<float>(i) /
                           static_cast<float>(segments);
        const glm::vec2 direction{std::cos(angle), std::sin(angle)};

        const auto outerTop =
            addVertexReturningIndex(geometry, {direction.x, direction.y, 1.0f},
                                    {direction.x, direction.y, 0.0f}, packHalfThickness);
        const auto outerBottom =
            addVertexReturningIndex(geometry, {direction.x, direction.y, 1.0f},
                                    {direction.x, direction.y, 0.0f}, -packHalfThickness);
        const auto innerTop =
            addVertexReturningIndex(geometry, {direction.x, direction.y, 0.0f},
                                    {-direction.x, -direction.y, 0.0f}, packHalfThickness);
        const auto innerBottom =
            addVertexReturningIndex(geometry, {direction.x, direction.y, 0.0f},
                                    {-direction.x, -direction.y, 0.0f}, -packHalfThickness);

        addQuad(indices, outerTop, outerBottom, outer.bottom[(i + 1) % segments],
                outer.top[(i + 1) % segments]);
        addQuad(indices, innerTop, inner.top[(i + 1) % segments], inner.bottom[(i + 1) % segments],
                innerBottom);
    }

    return geometry;
}

TapeScene::Geometry TapeScene::buildRibbon() {
    Geometry geometry;
    auto& vertices = geometry.vertices;
    auto& indices = geometry.indices;

    constexpr int samples = 72;
    constexpr auto anchorCount = static_cast<int>(ribbonAnchors.size());

    // Catmull-Rom through the anchors, with the ends repeated so the curve starts
    // and finishes ON the reels rather than on a copy of one.
    const auto sample = [&](float t) -> glm::vec3 {
        const auto scaled = t * static_cast<float>(anchorCount - 1);
        const auto index = juce::jlimit(0, anchorCount - 2, static_cast<int>(scaled));
        // Indexed through size_t: ribbonAnchors is a std::array, whose operator[]
        // takes the array's own size_type, and `index` is an int computed from a
        // float. The three casts are the whole of the -Wsign-conversion warning
        // these lines used to raise on both Clang and GCC.
        const auto first = static_cast<std::size_t>(index);
        const auto second = static_cast<std::size_t>(juce::jmin(index + 1, anchorCount - 1));
        const auto third = static_cast<std::size_t>(juce::jmin(index + 2, anchorCount - 1));
        const auto fourth = static_cast<std::size_t>(juce::jmin(index + 3, anchorCount - 1));
        return catmullRom(ribbonAnchors[first], ribbonAnchors[second],
                          ribbonAnchors[third], ribbonAnchors[fourth],
                          scaled - static_cast<float>(index));
    };

    juce::uint32 previous[2]{};

    for (int i = 0; i <= samples; ++i) {
        const auto t = static_cast<float>(i) / static_cast<float>(samples);
        const auto point = sample(t);
        const auto before = sample(juce::jmax(0.0f, t - 0.01f));
        const auto after = sample(juce::jmin(1.0f, t + 0.01f));

        // The strip's width runs along the path's normal in the scene's own
        // plane, so the tape keeps its width as it turns and its face stays
        // turned to the camera.
        const auto tangent = after - before;
        const glm::vec3 side{-tangent.y, tangent.x, 0.0f};
        const auto sideLength = std::max(glm::length(side), 0.0001f);
        const auto offset = side * (tapeWidth * 0.5f / sideLength);

        // The payload is t, which is what the shader waves the tape with.
        const auto left = static_cast<juce::uint32>(vertices.size());
        addVertex(geometry, point - offset, {0.0f, 0.0f, 1.0f}, t);
        const auto right = left + 1;
        addVertex(geometry, point + offset, {0.0f, 0.0f, 1.0f}, t);

        if (i > 0)
            addQuad(indices, previous[0], left, right, previous[1]);

        previous[0] = left;
        previous[1] = right;
    }

    return geometry;
}

TapeScene::Geometry TapeScene::buildHead() {
    Geometry geometry;
    addBox(geometry, {0.0f, 0.0f, 0.0f}, {headHalfX, headHalfY, headHalfZ});
    return geometry;
}

TapeScene::Geometry TapeScene::buildGuideRoller() {
    Geometry geometry;
    constexpr int segments = 24;
    const float flangeHalf = guideRollerHalfZ * 0.14f;
    const float barrelHalf = guideRollerHalfZ * 0.62f;
    const float flangeOffset = barrelHalf + flangeHalf * 0.6f;

    addDisc(geometry, {0.0f, 0.0f, -flangeOffset}, guideRollerRadius, flangeHalf, segments);
    addDisc(geometry, {0.0f, 0.0f, 0.0f}, guideRollerRadius * 0.76f, barrelHalf, segments);
    addDisc(geometry, {0.0f, 0.0f, flangeOffset}, guideRollerRadius, flangeHalf, segments);
    return geometry;
}

std::shared_ptr<const std::vector<TapeScene::Geometry>> TapeScene::sharedSceneMeshes() {
    static const auto meshes = [] {
        auto built = std::make_shared<std::vector<Geometry>>();
        built->reserve(9);
        built->push_back(loadSlotModelOrFallback("model_reel_flange", buildReel));
        built->push_back(buildTapePack());
        built->push_back(buildRibbon());
        built->push_back(loadSlotModelOrFallback("model_head_block", buildHead));
        const auto bank = buildControlBank();
        built->push_back(
            loadSlotModelOrFallback("model_chassis_panel", [&] { return bank.body; }));
        built->push_back(
            loadSlotModelOrFallback("model_control_bank", [&] { return bank.knob; }));
        built->push_back(bank.key);
        built->push_back(bank.knobGlow);
        built->push_back(loadSlotModelOrFallback("model_guide_roller", buildGuideRoller));
        return std::shared_ptr<const std::vector<Geometry>>(std::move(built));
    }();
    return meshes;
}

TapeScene::ControlBank TapeScene::buildControlBank() {
    ControlBank bank;

    // -------------------------------------------------------------------------
    //  The face the controls are set into. One box, modelled at the scene's
    //  origin rather than at bankCentreZ, so drawSceneFrameOpenGL() places it
    //  with a single translation and the four meshes it draws share that one matrix.
    // -------------------------------------------------------------------------
    addBox(bank.body, {0.0f, 0.0f, 0.0f}, {bankHalfWidth, bankHalfHeight, bankHalfDepth});

    // -------------------------------------------------------------------------
    //  One knob, built round its own origin: a machined barrel with a knurled
    //  grip, a slightly domed face, and a pointer set into it.
    //
    //  Every radius below is a FRACTION of the knob's radius rather than a
    //  length, so one mesh is drawn at the size the bank asks for and a change to
    //  the knob is a change to all three of them at once.
    // -------------------------------------------------------------------------
    constexpr int segments = 32;

    // The body: the face and the back, with the knurl between them. The face is
    // a touch smaller than the grip so the rim reads as a machined step.
    addDisc(bank.knob, {0.0f, 0.0f, 0.020f}, 0.92f, 0.004f, segments);
    addDisc(bank.knob, {0.0f, 0.0f, -0.012f}, 0.94f, 0.004f, segments);
    addKnurl(bank.knob, 1.0f, -0.008f, 0.016f, segments);

    // The domed face. A stack of shrinking discs rather than a sphere: at twenty
    // pixels across the difference is invisible, and the rings cost a fifth of
    // the vertices. Each ring's radius is the circle's own, so the dome's
    // silhouette is round rather than a cone.
    for (int ring = 1; ring <= 3; ++ring) {
        const auto t = static_cast<float>(ring) / 3.0f;
        const auto radius = 0.92f * std::sqrt(juce::jmax(0.0f, 1.0f - t * t));
        addDisc(bank.knob, {0.0f, 0.0f, 0.020f + 0.016f * t}, radius, 0.003f, segments);
    }

    // The index mark: a raised bar from the hub to the rim. It is the whole of
    // how a user reads the knob's angle, so it is modelled rather than shaded - a
    // bar catches the key light on one side and goes dark on the other, which
    // reads at a glance where a painted line does not.
    addBox(bank.knob, {0.0f, 0.60f, 0.040f}, {0.045f, 0.34f, 0.012f});

    // -------------------------------------------------------------------------
    //  One keycap. A low prism with a shallow bevel, which is what a transport
    //  key on a deck is: flat enough to look pressed rather than turned.
    // -------------------------------------------------------------------------
    addBox(bank.key, {0.0f, 0.0f, 0.0f}, {0.94f, 0.82f, 0.90f});
    addBox(bank.key, {0.0f, 0.78f, 0.0f}, {0.72f, 0.62f, 0.30f});

    // -------------------------------------------------------------------------
    //  The lit disc: what a knob lays on the face when the machine is working.
    //  A disc of its own rather than a colour change on the body, because the
    //  glow is ADDITIVE - it is drawn with blending on, over whatever is behind
    //  it, so it can bleed past the knob's rim without a second geometry pass.
    // -------------------------------------------------------------------------
    addDisc(bank.knobGlow, {0.0f, 0.0f, 0.0f}, 1.0f, 0.0005f, segments, 1.0f);

    return bank;
}

//==============================================================================
//  Buffers
//==============================================================================
void TapeScene::uploadMesh(Mesh &mesh, const Geometry &geometry) {
    mesh.indexCount = static_cast<GLsizei>(geometry.indices.size());

    if (mesh.indexCount <= 0)
        return;

    if (mesh.vertexBuffer == 0)
        glGenBuffers(1, &mesh.vertexBuffer);

    if (mesh.indexBuffer == 0)
        glGenBuffers(1, &mesh.indexBuffer);

    glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(geometry.vertices.size() * sizeof(j37::render::SceneVertex)),
                 geometry.vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.indexBuffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(geometry.indices.size() * sizeof(std::uint32_t)),
                 geometry.indices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void TapeScene::releaseMesh(Mesh &mesh) noexcept {
    if (mesh.vertexBuffer != 0) {
        glDeleteBuffers(1, &mesh.vertexBuffer);
        mesh.vertexBuffer = 0;
    }

    if (mesh.indexBuffer != 0) {
        glDeleteBuffers(1, &mesh.indexBuffer);
        mesh.indexBuffer = 0;
    }

    mesh.indexCount = 0;
}

void TapeScene::drawMesh(const Mesh &mesh) {
    if (mesh.indexCount <= 0 || positionLocation < 0 || normalLocation < 0)
        return;

    if (vertexArray != 0)
        glBindVertexArray(vertexArray);

    // The attribute pointers are re-stated per mesh rather than once per VAO.
    // A vertex array remembers them, so this is redundant exactly when a VAO
    // exists - and having one code path that is right in both cases is worth
    // more here than the handful of redundant calls a 64 px column costs.
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
    glVertexAttribPointer(static_cast<GLuint>(positionLocation), 4, GL_FLOAT, GL_FALSE,
                          static_cast<GLsizei>(sizeof(j37::render::SceneVertex)), nullptr);
    glVertexAttribPointer(
        static_cast<GLuint>(normalLocation), 3, GL_FLOAT, GL_FALSE,
        static_cast<GLsizei>(sizeof(j37::render::SceneVertex)),
        reinterpret_cast<const void *>(
            static_cast<std::uintptr_t>(offsetof(j37::render::SceneVertex, normal))));
    glEnableVertexAttribArray(static_cast<GLuint>(positionLocation));
    glEnableVertexAttribArray(static_cast<GLuint>(normalLocation));

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.indexBuffer);
    glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);

    // A core profile will not draw again with VAO zero bound, and the editor's
    // 2D context is a different one, so nothing else is relying on it.
    if (vertexArray != 0)
        glBindVertexArray(0);
}

//==============================================================================
//  One frame, drawn from the frame
//
//  Every draw in a SceneFrame names a mesh, a matrix, a material and the three
//  numbers that material reads - so the OpenGL context can draw the same frame
//  a native backend receives, rather than a second copy of the deck's
//  arithmetic kept in step with it by hand. That second copy is what the two
//  keycaps and the lit discs used to be, and it is why a change to the bank had
//  to be made in two places.
//==============================================================================
void TapeScene::drawSceneFrameOpenGL(const j37::render::SceneFrame &frame) {
    if (shaderProgram == nullptr || frame.meshes == nullptr)
        return;

    // SceneFrame numbers its meshes in the order sharedSceneMeshes() builds
    // them, and these nine buffers are uploaded in that order.
    const Mesh *const meshes[] = {&reel,     &tapePack, &ribbon,   &head,
                                  &bankBody, &bankKnob, &bankKey,  &bankGlow,
                                  &guideRoller};
    constexpr std::uint32_t meshCount = sizeof(meshes) / sizeof(meshes[0]);

    shaderProgram->setUniformMat4("uViewProjection", frame.viewProjection.data(), 1, GL_FALSE);
    shaderProgram->setUniform("uLightDirection", frame.lightDirection[0],
                              frame.lightDirection[1], frame.lightDirection[2]);
    shaderProgram->setUniform("uTime", frame.timeSeconds);
    shaderProgram->setUniform("uDrive", frame.drive);
    shaderProgram->setUniform("uGlow", frame.glow);
    shaderProgram->setUniform("uTextureWeights", frame.textureWeights[0],
                              frame.textureWeights[1], frame.textureWeights[2]);

    bool glowBlending = false;

    for (const auto &draw : frame.draws) {
        if (draw.meshIndex >= meshCount)
            continue;

        // The frame carries a full 4x4 inverse transpose because a native
        // backend's shader multiplies a float4; the GLSL here declares a mat3,
        // whose nine entries are that matrix's first three columns of three.
        const std::array<float, 9> normalMatrix{draw.normalMatrix[0], draw.normalMatrix[1],
                                                draw.normalMatrix[2], draw.normalMatrix[4],
                                                draw.normalMatrix[5], draw.normalMatrix[6],
                                                draw.normalMatrix[8], draw.normalMatrix[9],
                                                draw.normalMatrix[10]};

        shaderProgram->setUniformMat4("uModel", draw.model.data(), 1, GL_FALSE);
        shaderProgram->setUniformMat3("uNormalMatrix", normalMatrix.data(), 1, GL_FALSE);
        shaderProgram->setUniform("uBaseColour", draw.baseColour[0], draw.baseColour[1],
                                  draw.baseColour[2]);
        shaderProgram->setUniform("uHighlightColour", draw.highlightColour[0],
                                  draw.highlightColour[1], draw.highlightColour[2]);
        shaderProgram->setUniform("uMode", static_cast<float>(draw.material));

        switch (draw.material) {
        case j37::render::SceneMaterial::tapePack:
            // Where this reel's pack starts and ends, in scene units.
            shaderProgram->setUniform("uPackInner", draw.parameters[0]);
            shaderProgram->setUniform("uPackOuter", draw.parameters[1]);
            break;
        case j37::render::SceneMaterial::ribbon:
            shaderProgram->setUniform("uFlutter", draw.parameters[0]);
            break;
        case j37::render::SceneMaterial::controlPanel:
            shaderProgram->setUniform("uPanelHalf", draw.parameters[0], draw.parameters[1],
                                      draw.parameters[2]);
            break;
        case j37::render::SceneMaterial::knob:
            shaderProgram->setUniform("uArcAngle", draw.parameters[0]);
            break;
        case j37::render::SceneMaterial::key:
            shaderProgram->setUniform("uKeyDown", draw.parameters[1]);
            break;
        case j37::render::SceneMaterial::glow:
            // A lit disc is light ON the face, so it is added rather than
            // composited - and uGlow here is the disc's own amount, not the
            // machine's, which is why it is restored after the draw.
            shaderProgram->setUniform("uGlow", draw.parameters[0]);
            if (!glowBlending) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                glowBlending = true;
            }
            break;
        case j37::render::SceneMaterial::solid:
            break;
        }

        drawMesh(*meshes[draw.meshIndex]);

        if (draw.material == j37::render::SceneMaterial::glow)
            shaderProgram->setUniform("uGlow", frame.glow);
    }

    if (glowBlending) {
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}

//==============================================================================
//  OpenGLRenderer
//==============================================================================
void TapeScene::newOpenGLContextCreated() {
    shaderProgram.reset();
    positionLocation = -1;
    normalLocation = -1;
    programLinked.store(0);

    // A 3.x core profile will not accept a draw with no vertex array bound; a
    // 1.x context has nowhere to bind one. The version test is the whole of the
    // difference between the two paths.
    if (openGLContext.getVersion().major >= 3)
        glGenVertexArrays(1, &vertexArray);

    shaderProgram = std::make_unique<juce::OpenGLShaderProgram>(openGLContext);

    if (shaderProgram->addVertexShader(prepare(vertexShaderSource, true)) &&
        shaderProgram->addFragmentShader(prepare(fragmentShaderSource, false)) &&
        shaderProgram->link()) {
        const auto programId = shaderProgram->getProgramID();
        positionLocation = glGetAttribLocation(programId, "aPosition");
        normalLocation = glGetAttribLocation(programId, "aNormal");

        // Both attributes have to exist for anything to be drawn, so a program
        // that linked but lost one counts as no program at all - which is what
        // makes the editor fall back to its flat transport instead of showing a
        // black rectangle.
        programLinked.store(positionLocation >= 0 && normalLocation >= 0 ? 1 : 0);
    }

    if (programLinked.load() != 0) {
        const auto sceneMeshes = sharedSceneMeshes();
        Mesh *const targets[] = {&reel,     &tapePack, &ribbon,   &head,
                                 &bankBody, &bankKnob, &bankKey,  &bankGlow,
                                 &guideRoller};
        for (std::size_t i = 0; i < sceneMeshes->size() && i < 9; ++i)
            uploadMesh(*targets[i], (*sceneMeshes)[i]);
    } else {
        releaseMesh(reel);
        releaseMesh(tapePack);
        releaseMesh(ribbon);
        releaseMesh(head);
        releaseMesh(bankBody);
        releaseMesh(bankKnob);
        releaseMesh(bankKey);
        releaseMesh(bankGlow);
        releaseMesh(guideRoller);
        shaderProgram.reset();
    }

    // Restart the clock, so a context that comes up an hour after the plugin
    // did not open with the reels at an angle of 9360 radians and a jump.
    timeOriginSeconds = 0.0;
    previousFrameSeconds = 0.0;
    repaint();
}

void TapeScene::openGLContextClosing() {
    programLinked.store(0);

    releaseMesh(reel);
    releaseMesh(tapePack);
    releaseMesh(ribbon);
    releaseMesh(head);
    releaseMesh(bankBody);
    releaseMesh(bankKnob);
    releaseMesh(bankKey);
    releaseMesh(bankGlow);
    releaseMesh(guideRoller);

    if (vertexArray != 0) {
        glDeleteVertexArrays(1, &vertexArray);
        vertexArray = 0;
    }

    shaderProgram.reset();
    positionLocation = -1;
    normalLocation = -1;
}

j37::render::SceneFrame TapeScene::advanceAndBuildFrame(int width, int height) {
    const auto level = outputLevel.load(std::memory_order_relaxed);
    const auto peak = outputPeak.load(std::memory_order_relaxed);
    const auto driveAmount = drive.load(std::memory_order_relaxed);
    const auto reduction = gainReduction.load(std::memory_order_relaxed);
    const auto flutter = wowFlutter.load(std::memory_order_relaxed);
    const auto speed = transportSpeed.load(std::memory_order_relaxed);

    const auto background = juce::Colour(backgroundColour.load(std::memory_order_relaxed));
    const auto body = juce::Colour(bodyColour.load(std::memory_order_relaxed));
    const auto highlight = juce::Colour(highlightColour.load(std::memory_order_relaxed));
    const auto tape = juce::Colour(tapeColour.load(std::memory_order_relaxed));

    // -------------------------------------------------------------------------
    //  Time. The reel angles are INTEGRATED rather than derived from elapsed
    //  seconds, so a transport that is sped up or stopped turns the reels by the
    //  right amount instead of snapping to wherever elapsed * speed happens to
    //  land - which is the difference between a machine changing speed and a
    //  machine stuttering.
    //
    //  The bank's own values lag the ones they follow, for the same reason: a
    //  real knob does not jump. Each is a one-pole filter with a time constant
    //  chosen per signal - the knobs settle in about a fifth of a second, the
    //  peak meter falls slowly enough to be read.
    // -------------------------------------------------------------------------
    const auto now = juce::Time::getMillisecondCounterHiRes();

    if (timeOriginSeconds <= 0.0) {
        timeOriginSeconds = now;
        previousFrameSeconds = now;
    }

    const auto elapsed = now - timeOriginSeconds;
    const auto frameSeconds = juce::jlimit(0.0, 0.1, now - previousFrameSeconds);
    previousFrameSeconds = now;

    const auto frame = static_cast<float>(frameSeconds);
    const auto follow = [frame](float current, float target, float timeConstant) {
        if (timeConstant <= 0.0f)
            return target;

        const auto coefficient = juce::jlimit(0.0f, 1.0f, frame / timeConstant);
        return current + (target - current) * coefficient;
    };

    bankDrive = follow(bankDrive, driveAmount, 0.18f);
    bankReduction = follow(bankReduction, reduction, 0.12f);

    // The peak readout rises on the signal and falls on its own clock, which is
    // what makes it read as a meter rather than as a copy of the level.
    bankPeak = juce::jmax(peak, bankPeak - frame * 0.8f);

    // The two keycaps: SPIN while the transport runs, REC while the machine is
    // doing something to the signal. Both are states of the machine, so both are
    // read from what the machine is already reporting rather than kept here.
    bankSpinning = speed > 0.05f;
    bankRecording = reduction > 0.02f || driveAmount > 0.25f;

    bankTransfer = follow(bankTransfer, tapeTransfer, 0.25f);

    if (! reducedMotion.load(std::memory_order_relaxed)) {
        supplyAngle = std::fmod(supplyAngle + frame * 2.6f * speed,
                                static_cast<float>(juce::MathConstants<float>::twoPi));
        takeUpAngle = std::fmod(takeUpAngle + frame * 2.3f * speed,
                                static_cast<float>(juce::MathConstants<float>::twoPi));

        if (speed > 0.001f) {
            // Tape off the supply reel and onto the take-up one, faster when there
            // is signal to record. It is the one number in the scene that has to
            // remember anything, which is why it is a member and not a uniform.
            tapeTransfer = juce::jlimit(0.0f, 1.0f, tapeTransfer + frame * (0.010f + 0.075f * level));
        }
    }

    // -------------------------------------------------------------------------
    //  The camera. Perspective rather than orthographic, because a real transport
    //  is seen at an angle and the convergence is most of what sells it.
    //
    //  The distance is solved rather than fixed: the column is about a quarter as
    //  wide as it is tall, so a camera placed for the content alone would crop
    //  the reels the moment the deck got a few pixels shorter. Backing off until
    //  the scene's own half-extents fit the FRAME keeps the same composition at
    //  the panel's minimum and at the size it opens at, and the near and far
    //  planes follow the distance so the depth buffer is not asked to resolve a
    //  40-unit range to tell a pack's front face from its back.
    // -------------------------------------------------------------------------
    const auto aspect = static_cast<float>(width) / static_cast<float>(height);
    const auto halfFovTangent =
        std::tan(cameraFieldOfViewDegrees * juce::MathConstants<float>::pi / 360.0f);
    const auto requiredHalfHeight = std::max(sceneHalfHeight, sceneHalfWidth / aspect);
    const auto cameraDistance = requiredHalfHeight / halfFovTangent + sceneHalfDepth;

    const auto projection =
        glm::perspective(cameraFieldOfViewDegrees * juce::MathConstants<float>::pi / 180.0f, aspect,
                         std::max(0.05f, cameraDistance - 1.2f), cameraDistance + 1.2f);

    const auto viewProjection =
        projection * glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, -cameraDistance});

    // The deck plate is turned twice, which is the whole of the 3D in the
    // composition: down onto it, and round towards the operator's left.
    const auto scene = glm::rotate(glm::mat4(1.0f), cameraPitchRadians, {1.0f, 0.0f, 0.0f}) *
                       glm::rotate(glm::mat4(1.0f), cameraYawRadians, {0.0f, 1.0f, 0.0f});

    // The frame is the whole picture: the reels and their packs, the head, the
    // ribbon and the control bank in front of them. Building it once here and
    // handing it to whichever backend is active is the boundary every renderer
    // consumes, so the OpenGL window and a native adapter's surface draw the
    // same scene rather than two that can drift apart.
    auto sceneFrame = buildSceneFrame(width, height, elapsed, viewProjection, scene,
                                      background, body, highlight, tape, driveAmount,
                                      flutter, reduction, static_cast<float>(elapsed));
    jassert(j37::render::isValid(sceneFrame));
    return sceneFrame;
}

void TapeScene::renderOpenGL() {
    // The GL thread names itself on its first frame. A relaxed load and, once, a
    // single store: nothing here allocates, locks or touches the message thread.
    if (j37diag::enabled() && j37diag::recordedThreadId(j37diag::ThreadSlot::gl) == 0) {
        j37diag::recordThread(j37diag::ThreadSlot::gl);
        j37diag::note("gl: the deck drew its first frame");
    }

    if (programLinked.load() == 0 || shaderProgram == nullptr)
        return;

    const auto width = getWidth();
    const auto height = getHeight();

    if (width <= 0 || height <= 0)
        return;

    // One call advances the reels, the bank's lagged readouts and the tape's
    // transfer, then returns the frame to draw. The clear colour comes from the
    // frame itself, so the surface being cleared is always the background the
    // frame was built for.
    const auto sceneFrame = advanceAndBuildFrame(width, height);
    const auto background = juce::Colour::fromFloatRGBA(sceneFrame.backgroundColour[0],
                                                         sceneFrame.backgroundColour[1],
                                                         sceneFrame.backgroundColour[2],
                                                         sceneFrame.backgroundColour[3]);

    // Save shared-context GL state before configuring this scene pass.
    // Blend factors are saved per channel rather than as one pair: GL_BLEND_SRC
    // and GL_BLEND_DST are desktop-GL spellings that the ES headers do not carry
    // at all, and the control bank below sets both channels together - so a
    // restore that only knew about the colour pair would flatten an
    // alpha-blend the caller had set separately.
    GLint previousDepthFunction = GL_LESS;
    GLint previousBlendSourceRgb = GL_ONE;
    GLint previousBlendDestinationRgb = GL_ZERO;
    GLint previousBlendSourceAlpha = GL_ONE;
    GLint previousBlendDestinationAlpha = GL_ZERO;
    GLint previousViewport[4]{};
    GLint previousProgram = 0;
    GLint previousVertexArray = 0;
    GLint previousArrayBuffer = 0;
    GLint previousElementBuffer = 0;
    GLboolean previousDepthWrite = GL_TRUE;
    const auto previousDepthTest = glIsEnabled(GL_DEPTH_TEST);
    const auto previousBlend = glIsEnabled(GL_BLEND);
    const auto previousCull = glIsEnabled(GL_CULL_FACE);
    glGetIntegerv(GL_DEPTH_FUNC, &previousDepthFunction);
    glGetIntegerv(GL_BLEND_SRC_RGB, &previousBlendSourceRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &previousBlendDestinationRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &previousBlendSourceAlpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &previousBlendDestinationAlpha);
    glGetIntegerv(GL_VIEWPORT, previousViewport);
    glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previousArrayBuffer);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &previousElementBuffer);
    if (vertexArray != 0)
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVertexArray);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthWrite);

    glViewport(0, 0, width, height);
    juce::OpenGLHelpers::clear(background);
    glDepthMask(GL_TRUE);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);

    shaderProgram->use();

    drawSceneFrameOpenGL(sceneFrame);

    glDepthFunc(static_cast<GLenum>(previousDepthFunction));
    glDepthMask(previousDepthWrite);
    glBlendFuncSeparate(static_cast<GLenum>(previousBlendSourceRgb),
                        static_cast<GLenum>(previousBlendDestinationRgb),
                        static_cast<GLenum>(previousBlendSourceAlpha),
                        static_cast<GLenum>(previousBlendDestinationAlpha));
    if (previousDepthTest)
        glEnable(GL_DEPTH_TEST);
    else
        glDisable(GL_DEPTH_TEST);
    if (previousBlend)
        glEnable(GL_BLEND);
    else
        glDisable(GL_BLEND);
    if (previousCull)
        glEnable(GL_CULL_FACE);
    else
        glDisable(GL_CULL_FACE);
    glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);
    glUseProgram(static_cast<GLuint>(previousProgram));
    if (vertexArray != 0)
        glBindVertexArray(static_cast<GLuint>(previousVertexArray));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previousArrayBuffer));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(previousElementBuffer));
}
