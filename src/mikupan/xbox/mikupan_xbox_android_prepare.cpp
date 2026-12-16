#ifdef __ANDROID__

#include "mikupan/io/mikupan_file_c.h"
#include "mikupan/debug/mikupan_logging.h"
#include "mikupan_xbox_armored_action.h"
#include "mikupan_xbox_armored_assets.h"
#include "mikupan_xbox_character_runtime_models.h"
#include "mikupan_xbox_character_scene_source.h"
#include "mikupan_xbox_character_texture_build.h"
#include "mikupan_xbox_component_import.h"
#include "mikupan_xbox_ending.h"
#include "mikupan_xbox_gallery_assets.h"
#include "mikupan_xbox_ghost.h"
#include "mikupan_xbox_hint.h"
#include "mikupan_xbox_import.h"
#include "mikupan_xbox_items.h"

#include <filesystem>
#include <string>

namespace
{
bool prepared = false;
} // namespace

/// Imports the Japanese Xbox extras that MikuPan reads at runtime. The Android
/// build has no interactive preparation screen, so this runs once on the frame
/// where the PlayStation 2 data has been accepted. Every step is optional: a
/// missing or invalid Xbox tree leaves the PlayStation 2 game untouched.
extern "C" void MikuPanXbox_PrepareAndroidExtras(void)
{
    if (prepared)
    {
        return;
    }
    prepared = true;

    char root[1024];
    if (!MikuPan_GetActiveDataRootPath(root, sizeof(root)))
    {
        info_log("Xbox: the data folder path is too long; extras are skipped");
        return;
    }

    const std::filesystem::path binary(root);
    std::error_code error;
    if (!std::filesystem::is_directory(binary, error))
    {
        return;
    }

    using namespace MikuPan::Xbox;

    info_log("Xbox: looking for Japanese Xbox assets in %s",
             binary.generic_string().c_str());

    const auto gallery =
        PrepareGalleryAssets(binary, binary / std::filesystem::path(GalleryCacheRelativePath));
    if (gallery == GalleryImportResult::Imported)
    {
        info_log("Xbox: gallery assets imported");
    }

    /* Character models and their textures mirror the Windows startup
     * pipeline; every step is optional and leaves the PS2 game untouched. */
    const auto character_sources = PrepareCharacterModelSources(
        binary, binary / ".mikupan-xbox" / "character-model-source-v1");
    std::string texture_error;
    const auto texture_result =
        PrepareCharacterTextureRuntimeCache(binary, nullptr, &texture_error);
    if ((character_sources == ComponentImportResult::Imported ||
         character_sources == ComponentImportResult::Cached) &&
        (texture_result == CharacterTextureBuildResult::Built ||
         texture_result == CharacterTextureBuildResult::Cached))
    {
        std::string model_error;
        if (PrepareRuntimeCharacterModels(binary, model_error))
        {
            std::string scene_error;
            const auto scenes = PrepareMikuSceneMimeSources(binary, &scene_error);
            if (MikuSceneMimeSourcesPrepared())
            {
                info_log("Xbox: prepared %zu character scene groups",
                         PreparedMikuSceneMimeGroupCount());
            }
            else if (scenes == ComponentImportResult::InvalidSource ||
                     scenes == ComponentImportResult::WriteFailed)
            {
                info_log("Xbox: character scene data unavailable: %s",
                         scene_error.c_str());
            }
        }
        else
        {
            info_log("Xbox: character model conversion failed: %s",
                     model_error.c_str());
        }
    }

    MikuPanXbox::PrepareXboxMapItems(binary);
    MikuPanXbox::PrepareGhostSources(binary);
    MikuPanXbox::PrepareFatalCandleHintSource(binary);
    PrepareEndingAssets(binary);
    PrepareArmoredDamageSource(binary);

    std::string armored_error;
    const auto armored = PrepareArmoredActionSource(binary, &armored_error);
    if (armored == ComponentImportResult::InvalidSource ||
        armored == ComponentImportResult::WriteFailed)
    {
        info_log("Xbox: armored action data unavailable: %s",
                 armored_error.c_str());
    }

    const auto just_kill_cache =
        binary / std::filesystem::path(JustKillSourceCacheRelativePath);
    const auto just_kill =
        PrepareJustKillSpriteSource(binary, just_kill_cache);
    if (just_kill == ComponentImportResult::Imported ||
        just_kill == ComponentImportResult::Cached)
    {
        const auto source = ReadJustKillSpriteSource(binary, just_kill_cache);
        if (!source || !SetJustKillSpriteSource(*source))
        {
            info_log("Xbox: Just Kill sprite source is not decodable");
        }
    }

    info_log("Xbox: extras ready=%d story=%d gallery=%d",
             GalleryAssetsReady() ? 1 : 0,
             FatalStoryAssetsReady() ? 1 : 0,
             GalleryScrollReady() ? 1 : 0);
}

#endif // __ANDROID__
