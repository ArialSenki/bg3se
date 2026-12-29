#include <CoreLib/JsonLibs.h>
#include <Extender/Shared/VirtualTextureMerge.inl>
// Encoding precedes decoding, as reading uniform tiles requires BC3 encoding
#include <Extender/Shared/VTTileEncode.inl>
#include <Extender/Shared/VTTileDecode.inl>
#include <Extender/Shared/VTMipGenerator.inl>

BEGIN_SE()

std::optional<STDString> MergeGTS(vt::GTSStitchedFileGroup const& group, vt::GTSCache& cache)
{
    DEBUG("Creating merged virtual texture group #%d", group.Index);

    vt::GTSStitchedFile stitched;
    stitched.TileSets = group.TileSets;
    stitched.Index = group.Index;

    vt::MergedTileSetGeometryCalculator geom;
    geom.TileSets = stitched.TileSets;
    if (!geom.DoAutoPlacement()) {
        ERR("(#%d) Failed to calculate merged tileset geometry, virtual textures will not be available!", group.Index);
        return {};
    }

    DEBUG("(#%d) Merged geometry: %d x %d tiles (%d x %d px)",
        group.Index,
        geom.TotalWidth, geom.TotalHeight,
        geom.TotalWidth * 128, geom.TotalHeight * 128
    );

    stitched.Init(geom.TotalWidth, geom.TotalHeight);
    if (stitched.Build(cache)) {
        DEBUG("(#%d) Built merged GTS: %s", group.Index, stitched.OutputPath.c_str());
        return stitched.OutputPath;
    } else {
        ERR("(#%d) Merged tile set build failed, virtual textures will not be available!", group.Index);
        return {};
    }
}

struct GTSMapping
{
    std::optional<STDString> MappedPath;
};

bool MergeGTS(HashMap<STDString, GTSMapping>& relativePaths, vt::GTSCache& cache)
{
    DEBUG("Computing merged virtual texture groups");

    // Groups and mip generation borrow the source buffers through the entire build.
    Array<GameUniquePtr<vt::GTSFile>> owners;
    Array<vt::GTSFile*> tileSets;
    for (auto const& path : relativePaths) {
        auto reader = GetStaticSymbols().MakeFileReader(path.Key(), PathRootType::Data);
        if (reader.Buf() && reader.Size() <= UINT32_MAX) {
            auto gts = MakeUnique<vt::GTSFile>();
            auto absPath = GetStaticSymbols().ToPath(path.Key(), PathRootType::Data);
            gts->DataPath = path.Key();
            gts->AbsolutePath = absPath;
            gts->Buf.resize((uint32_t)reader.Size());
            std::copy(static_cast<uint8_t*>(reader.Buf()), static_cast<uint8_t*>(reader.Buf()) + reader.Size(), gts->Buf.begin());
            try {
                gts->Read();
                cache.TrackGTS(path.Key(), gts->Buf.data(), reader.Size());
                tileSets.push_back(gts.get());
                owners.push_back(std::move(gts));
            } catch (std::runtime_error& e) {
                ERR("Failed to load VT '%s': %s", path.Key().c_str(), e.what());
            }
        } else {
            ERR("Referenced VT tileset is unavailable or too large: %s", path.Key().c_str());
        }
    }

    // We need at least one loaded tileset to proceed with stitching
    if (tileSets.empty()) {
        ERR("Unable to merge tileset, no source tilesets loaded");
        return false;
    }

    auto groups = vt::ComputeGroups(tileSets);
    DEBUG("Building %d output tile sets", groups.size());

    for (auto const& group : groups) {
        std::optional<STDString> mergedPath;
        try {
            mergedPath = MergeGTS(group, cache);
        } catch (std::runtime_error& e) {
            ERR("(#%d) Failed to merge VT group: %s", group.Index, e.what());
        }

        if (mergedPath) {
            for (auto gts : group.TileSets) {
                for (auto& input : relativePaths) {
                    if (input.Key() == gts->DataPath) {
                        input.Value().MappedPath = mergedPath;
                        break;
                    }
                }
            }
        }
    }

    return true;
}


void VirtualTextureHelpers::Load()
{
    std::lock_guard _(lock_);

    if (gExtender->GetConfig().MergeVirtualTextures) {
        // The global tile sets may already be open. Never remove them without replacements.
        WARN("MergeVirtualTextures is not supported. Keeping existing game tile sets.");
    }

    RebuildIfNecessary();
    BindSEVirtualTextures();
}


void VirtualTextureHelpers::BindSEVirtualTextures()
{
    auto pendingRemaps = gtsPaths_;

    auto banks = GetStaticSymbols().GetCurrentResourceBank();
    auto vtManager = (*GetStaticSymbols().ls__gGlobalResourceManager)->VirtualTextureManager;
    auto bank = banks->Container.Banks[(unsigned)ResourceBankType::VirtualTexture];

    // One texture of each SE tile set, used for opening the tile set, and the number of textures that need it
    struct TileSetUse
    {
        FixedString GTS;
        FixedString FileName;
        resource::VirtualTextureResource* Texture;
        uint32_t NumTextures;
    };
    Array<TileSetUse> tileSets;

    for (auto const& res : bank->Resources) {
        auto tex = static_cast<resource::VirtualTextureResource*>(res.Value);
        auto remap = pendingRemaps.try_get(tex->GTexFileName);
        if (remap) {
            auto use = std::find_if(tileSets.begin(), tileSets.end(), [&](TileSetUse const& u) { return u.GTS == *remap; });
            if (use != tileSets.end()) {
                use->NumTextures++;
                tex->TileSetFileName = use->FileName;
            } else {
                auto path = GetStaticSymbols().ToPath(remap->GetStringView(), PathRootType::Data, false);
                auto gtsGuid = gtsToGuid_.try_get(*remap);
                auto registered = gtsGuid ? vtManager->TileSets.try_get(*gtsGuid) : nullptr;
                if (!registered || registered->FullPath != path) {
                    // A replacement manager can be empty, or already own this GUID.
                    if (!gtsGuid || registered) {
                        gtsGuid = gtsToGuid_.set(*remap, Guid::Generate());
                    }
                    vtManager->TileSets.set(*gtsGuid, Path{ path });
                }

                tex->TileSetFileName = FixedString(gtsGuid->ToString());
                tileSets.push_back(TileSetUse{ *remap, tex->TileSetFileName, tex, 1 });
            }

            pendingRemaps.remove(tex->GTexFileName);
        }
    }

    // The game has a limited number of slots for open tile sets (64, shared with its own 16 and those of other mods).
    // The ones needed by the most textures go first, in case there aren't enough slots for all of them, and a tile set
    // that doesn't get one is reported. This can't free slots taken before SE opens its own. (#585)
    std::stable_sort(tileSets.data(), tileSets.data() + tileSets.size(), [](TileSetUse const& a, TileSetUse const& b) {
        return a.NumTextures > b.NumTextures;
    });

    for (auto const& use : tileSets) {
        if (use.Texture->GTSIndex == 0xff) {
            use.Texture->Load(*GetStaticSymbols().ls__gGlobalResourceManager);
        }

        if (use.Texture->GTSIndex == 0xff) {
            ERR("The game couldn't open virtual tile set '%s'; %d textures that use it will be black. The game can only keep 64 tile sets open, and %d are registered by mods.",
                use.GTS.GetString(), use.NumTextures, vtManager->TileSets.size());
        } else {
            DEBUG("Virtual tile set '%s' opened in slot %d (%d textures)", use.GTS.GetString(), use.Texture->GTSIndex, use.NumTextures);
        }
    }

    for (auto const& remap : pendingRemaps) {
        WARN("No resource found for virtual texture with GTexName '%s', can't remap", remap.Key().GetString());
    }
}


void VirtualTextureHelpers::RebuildIfNecessary()
{
    // Resource names can change even when the set of input files is identical.
    // Reuse only source-to-output mappings, never last load's resource associations.
    gtsPaths_ = CollectRemaps();
    std::unordered_set<FixedString> gtsFiles;
    for (auto const& path : gtsPaths_) {
        gtsFiles.insert(path.Value());
    }

    if (gtsFiles.empty()) {
        mergedPaths_.clear();
        cache_ = {};
        return;
    }

    if (gtsFiles.size() == 1) {
        // A single GTS bypasses merging but can still change at the same path.
        mergedPaths_.clear();
        auto const& file = *gtsFiles.begin();
        auto path = STDString(file.GetStringView());
        if (cache_.Sources.size() == 1 && cache_.Outputs.empty()
            && cache_.Sources[0].Path == path && cache_.IsCurrent()) {
            return;
        }

        cache_ = {};
        auto reader = GetStaticSymbols().MakeFileReader(path, PathRootType::Data);
        if (reader.Buf() && reader.Size() <= UINT32_MAX) {
            cache_.TrackGTS(path, reader.Buf(), reader.Size());
            // Keep the existing registration while this source is unavailable.
            gtsToGuid_.remove(file);
        }
        return;
    }

    if (NeedsRebuild(gtsFiles)) {
        mergedPaths_.clear();
        cache_ = {};
        HashMap<STDString, GTSMapping> sourceGts;
        for (auto const& path : gtsFiles) {
            sourceGts.set(STDString(path.GetStringView()), GTSMapping{});
        }

        if (!MergeGTS(sourceGts, cache_)) {
            gtsPaths_.clear();
            return;
        }

        for (auto const& input : sourceGts) {
            if (input.Value().MappedPath) {
                auto output = FixedString(*input.Value().MappedPath);
                mergedPaths_.set(FixedString(input.Key()), output);
            }
        }

        // Partial builds are retried on each load. Reuse their registrations
        // until a complete rebuild can replace the local GUIDs in one step.
        // Never retire registrations or active slots owned by the engine.
        if (cache_.Complete && mergedPaths_.size() == gtsFiles.size()) {
            for (auto const& mapping : mergedPaths_) {
                gtsToGuid_.remove(mapping.Value());
            }
        }
    }

    for (auto& path : gtsPaths_) {
        if (auto merged = mergedPaths_.try_get(path.Value())) {
            path.Value() = *merged;
        }
    }

    // Keep successful groups and original paths for this load, but retry incomplete builds.
    if (!cache_.Complete || mergedPaths_.size() != gtsFiles.size()) {
        mergedPaths_.clear();
        cache_ = {};
    }
}


bool VirtualTextureHelpers::NeedsRebuild(std::unordered_set<FixedString> const& newTileSets)
{
    if (newTileSets.size() != mergedPaths_.size()) {
        return true;
    }

    for (auto const& path : newTileSets) {
        if (!mergedPaths_.try_get(path)) {
            return true;
        }
    }

    return !cache_.IsCurrent();
}

HashMap<FixedString, FixedString> VirtualTextureHelpers::CollectRemaps()
{
    HashMap<FixedString, FixedString> remaps;

    auto modManager = GetStaticSymbols().GetModManagerClient();
    for (auto const& mod : modManager->LoadOrderedModules) {
        auto virtualTextureConfig = "Mods/" + mod.Info.Directory + "/ScriptExtender/VirtualTextures.json";
        auto reader = GetStaticSymbols().MakeFileReader(virtualTextureConfig, PathRootType::Data);

        if (reader.IsLoaded()) {
            DEBUG("Loading virtual texture mappings: %s", virtualTextureConfig.c_str());
            auto configText = reader.ToString();

            rapidjson::Document root;
            if (root.Parse(configText.c_str()).HasParseError() || !root.IsObject()) {
                OsiError("Unable to parse virtual texture configuration for mod '" << mod.Info.Name << "'");
            } else {
                auto mappings = root.FindMember("Mappings");
                if (mappings != root.MemberEnd() && mappings->value.IsArray()) {
                    for (auto const& mapping : mappings->value.GetArray()) {
                        if (mapping.IsObject() 
                            && mapping.HasMember("GTexName")
                            && mapping.HasMember("GTS")
                            && mapping["GTexName"].IsString() 
                            && mapping["GTS"].IsString()) {
                            auto gTex = STDString(mapping["GTexName"].GetString());
                            auto gts = STDString(mapping["GTS"].GetString());
                            if (!gTex.empty() && !gts.empty()) {
                                remaps.set(FixedString(gTex), FixedString(gts));
                            }
                        }
                    }
                }
            }
        }
    }

    return remaps;
}

END_SE()
