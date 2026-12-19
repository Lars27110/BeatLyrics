#include "FontLoader.hpp"

#include "main.hpp"

#include "System/Collections/Generic/List_1.hpp"
#include "TMPro/TMP_FontAsset.hpp"
#include "UnityEngine/Font.hpp"
#include "UnityEngine/HideFlags.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Shader.hpp"
#include "UnityEngine/Texture2D.hpp"

#include "bsml/shared/Helpers/getters.hpp"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>

extern unsigned char const kMontserratData[];
extern std::size_t const kMontserratSize;

namespace Lyrics::FontLoader {
namespace {

constexpr char const* kFileName = "Montserrat-ExtraBoldItalic.ttf";

TMPro::TMP_FontAsset* asset = nullptr;
int failures = 0;

bool Alive(UnityEngine::Object* o) { return o != nullptr && UnityEngine::Object::IsNativeObjectAlive(o); }

std::string FontPath() {
    std::string dir = getDataDir(std::string_view(MOD_ID));
    if (!dir.empty() && dir.back() != '/') dir.push_back('/');
    return dir + kFileName;
}

// Unity unloads assets nobody references from the scene: keep ours.
void Pin(UnityEngine::Object* o) {
    if (Alive(o)) o->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
}

}  // namespace

void ExtractEmbedded() {
    try {
        std::string path = FontPath();
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        if (std::filesystem::exists(path, ec) && std::filesystem::file_size(path, ec) == kMontserratSize) return;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<char const*>(kMontserratData), static_cast<std::streamsize>(kMontserratSize));
        out.close();
        Logger.info("Font written to {} ({} bytes)", path, kMontserratSize);
    } catch (std::exception const& e) {
        Logger.warn("Could not write the font file: {}", e.what());
    }
}

TMPro::TMP_FontAsset* Get() {
    if (Alive(asset)) return asset;
    asset = nullptr;
    if (failures >= 3) return nullptr;

    std::string path = FontPath();
    auto font = UnityEngine::Font::New_ctor(StringW(path));
    if (!Alive(font)) {
        ++failures;
        Logger.warn("Font: could not load {}", path);
        return nullptr;
    }
    Pin(font);

    auto created = TMPro::TMP_FontAsset::CreateFontAsset(font);
    if (!Alive(created.ptr())) {
        ++failures;
        Logger.warn("Font: TextMeshPro could not build a font asset");
        return nullptr;
    }

    // Keep TextMeshPro's own material (it matches the atlas). Only borrow the game's shader if TextMeshPro
    // could not find one.
    auto* baseFont = BSML::Helpers::GetMainTextFont();
    auto material = created->material;
    if (Alive(material.ptr())) {
        auto shader = material->get_shader();
        if ((!Alive(shader.ptr()) || !shader->get_isSupported()) && Alive(baseFont) && Alive(baseFont->material.ptr())) {
            material->set_shader(baseFont->material->get_shader().ptr());
            Logger.info("Font: replaced a missing shader by the game's text shader");
        }
        auto atlas = created->get_atlasTexture();
        if (Alive(atlas.ptr()) && material->HasProperty(StringW("_MainTex"))) material->SetTexture(StringW("_MainTex"), atlas.ptr());
        auto finalShader = material->get_shader();
        Logger.info("Font: shader '{}', atlas {}", Alive(finalShader.ptr()) ? static_cast<std::string>(finalShader->get_name()) : std::string("NONE"),
                    Alive(atlas.ptr()));
    }

    // Self-check: a font that cannot produce a plain 'A' would draw white boxes. Refuse it and let the
    // caller keep the game's font.
    if (!created->HasCharacter(u'A', false, true)) {
        failures = 3;
        Logger.warn("Font: Montserrat cannot produce glyphs here, keeping the game's font");
        return nullptr;
    }
    created->TryAddCharacters(StringW("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .,;:!?'-\"()"), false);

    // Characters Montserrat does not have (CJK, ...) fall back to the game's fonts.
    if (Alive(baseFont)) {
        auto fallbacks = System::Collections::Generic::List_1<UnityW<TMPro::TMP_FontAsset>>::New_ctor();
        fallbacks->Add(UnityW<TMPro::TMP_FontAsset>(baseFont));
        created->set_fallbackFontAssetTable(fallbacks);
    }

    Pin(created.ptr());
    Pin(created->material.ptr());
    Pin(created->get_atlasTexture().ptr());
    asset = created.ptr();
    Logger.info("Font: Montserrat ExtraBold Italic ready");
    return asset;
}

}  // namespace Lyrics::FontLoader
