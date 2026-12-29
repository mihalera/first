// =============================================================================
//  Unit tests for the live 3D studio software rasterizer -
//  Source/GUI/SceneSoftwareRenderer.h.
// =============================================================================
#include "GUI/SceneModelFormat.h"
#include "GUI/SceneSoftwareRenderer.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <vector>

namespace sw = j37::render::sw3d;

TEST_CASE("SceneSoftwareRenderer: zero size, empty draws, and NaN matrices are safe") {
    sw::Framebuffer ss, out;
    sw::SceneConfig cfg;
    const auto box = sw::makeBoxMesh(1.0f, 1.0f, 1.0f);

    sw::render(0, 0, {}, cfg, ss, out);
    CHECK(out.width == 0);
    CHECK(out.height == 0);

    sw::render(32, 32, {}, cfg, ss, out);
    CHECK(out.width == 0);

    sw::Mat4 bad;
    bad.m[0] = std::numeric_limits<float>::quiet_NaN();
    sw::Material mat;
    sw::render(32, 32, { { &box, bad, mat } }, cfg, ss, out);
    CHECK(out.width == 32);
    CHECK(out.height == 32);
    CHECK(out.rgba.size() == 32u * 32u * 4u);
}

TEST_CASE("SceneSoftwareRenderer: opaque depth occlusion hides farther box") {
    sw::Framebuffer ss, out;
    sw::SceneConfig cfg;
    cfg.eye = { 0.0f, -3.0f, 0.0f };
    cfg.target = { 0.0f, 0.0f, 0.0f };
    cfg.up = { 0.0f, 0.0f, 1.0f };
    cfg.enableShadow = false;

    const auto box = sw::makeBoxMesh(1.2f, 0.4f, 1.2f);
    sw::Material red { sw::MaterialKind::emissive, { 1.0f, 0.05f, 0.05f }, {}, 0.0f, 0.5f, 1.0f, 1.0f, 1.0f };
    sw::Material blue { sw::MaterialKind::emissive, { 0.05f, 0.1f, 1.0f }, {}, 0.0f, 0.5f, 1.0f, 1.0f, 1.0f };

    // Drawn far first or near first — depth buffer must always show the near red box at center
    sw::render(64, 64,
               { { &box, sw::Mat4::translate(0.0f,  0.8f, 0.0f), blue },
                 { &box, sw::Mat4::translate(0.0f, -0.8f, 0.0f), red } },
               cfg, ss, out, false);

    const std::size_t mid = (32u * 64u + 32u) * 4u;
    CHECK(out.rgba[mid + 3] == 255);
    CHECK(out.rgba[mid + 0] > out.rgba[mid + 2] + 80);
}

TEST_CASE("SceneSoftwareRenderer: glass pass preserves glowing emissive pixels behind it") {
    sw::Framebuffer ss, out;
    sw::SceneConfig cfg;
    cfg.eye = { 0.0f, -3.0f, 0.0f };
    cfg.target = { 0.0f, 0.0f, 0.0f };
    cfg.up = { 0.0f, 0.0f, 1.0f };
    cfg.enableShadow = false;
    cfg.warmLightCount = 1;
    cfg.warmLightPos = { sw::Vec3 { 0.0f, 0.0f, 0.0f } };
    cfg.warmLightStrength = 0.8f;

    const auto core = sw::makeBoxMesh(0.6f, 0.2f, 0.8f);
    const auto bulb = sw::makeCylinderMesh(0.7f, 1.4f, 24);
    sw::Material heater { sw::MaterialKind::emissive, { 1.0f, 0.45f, 0.08f }, {}, 0.0f, 0.5f, 1.5f, 1.0f, 1.0f };
    sw::Material glass { sw::MaterialKind::glass, { 0.92f, 0.95f, 0.99f }, {}, 0.0f, 0.06f, 0.0f, 0.20f, 1.0f };

    sw::render(64, 64,
               { { &core, sw::Mat4::identity(), heater },
                 { &bulb, sw::Mat4::multiply(sw::Mat4::translate(0.0f, 0.0f, 0.0f), sw::Mat4::identity()), glass } },
               cfg, ss, out, false);

    const std::size_t mid = (32u * 64u + 32u) * 4u;
    CHECK(out.rgba[mid + 3] == 255);
    CHECK(out.rgba[mid + 0] > 180);
    CHECK(out.rgba[mid + 0] > out.rgba[mid + 2]);
}

TEST_CASE("SceneSoftwareRenderer: rotating mesh changes rendered pixels") {
    sw::Framebuffer ss, outA, outB;
    sw::SceneConfig cfg;
    cfg.eye = { 0.0f, -2.5f, 1.2f };
    cfg.target = { 0.0f, 0.0f, 0.0f };
    cfg.up = { 0.0f, 0.0f, 1.0f };
    cfg.enableShadow = false;

    const auto box = sw::makeBoxMesh(1.4f, 0.35f, 0.4f);
    sw::Material metal { sw::MaterialKind::brushedMetal, { 0.82f, 0.85f, 0.90f }, {}, 0.9f, 0.22f, 0.0f, 1.0f, 1.0f };

    sw::render(64, 64, { { &box, sw::Mat4::rotateZ(0.0f), metal } }, cfg, ss, outA, false);
    sw::render(64, 64, { { &box, sw::Mat4::rotateZ(0.95f), metal } }, cfg, ss, outB, false);

    int diffPixels = 0;
    for (std::size_t i = 0; i < outA.rgba.size(); i += 4)
        if (std::abs(static_cast<int>(outA.rgba[i]) - static_cast<int>(outB.rgba[i])) > 12)
            ++diffPixels;

    CHECK(diffPixels > 40);
}

TEST_CASE("SceneSoftwareRenderer: decodes and renders shipped vinyl platter .j37mesh") {
    std::ifstream f("Assets/models/model_vinyl_platter.j37mesh", std::ios::binary | std::ios::ate);
    REQUIRE(f.is_open());
    const auto sz = f.tellg();
    REQUIRE(sz > 0);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz));
    f.seekg(0, std::ios::beg);
    f.read(reinterpret_cast<char*>(bytes.data()), sz);

    j37::render::SceneMesh platter;
    REQUIRE(j37::render::decodeSceneModel(bytes.data(), bytes.size(), platter)
            == j37::render::SceneModelError::ok);

    sw::Framebuffer ss, out;
    sw::SceneConfig cfg;
    cfg.eye = { 0.0f, -1.8f, 1.2f };
    cfg.target = { 0.0f, 0.0f, 0.05f };
    cfg.up = { 0.0f, 0.0f, 1.0f };
    sw::Material alu { sw::MaterialKind::brushedMetal, { 0.85f, 0.87f, 0.90f }, {}, 0.92f, 0.20f, 0.0f, 1.0f, 2.0f };

    sw::render(96, 64, { { &platter, sw::Mat4::identity(), alu } }, cfg, ss, out, true);
    CHECK(out.width == 96);
    CHECK(out.height == 64);

    int opaque = 0;
    for (std::size_t i = 3; i < out.rgba.size(); i += 4)
        if (out.rgba[i] == 255)
            ++opaque;
    CHECK(opaque > 200);
}
