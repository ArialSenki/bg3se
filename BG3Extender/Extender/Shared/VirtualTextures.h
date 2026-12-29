#pragma once

#include <GameDefinitions/Base/Base.h>
#include <GameDefinitions/Resources.h>
#include <array>
#include <mutex>

BEGIN_NS(vt)

// Keep fingerprints of the GTS metadata and the GTP pages consumed by the
// generator. File paths and timestamps alone cannot identify packed resources.
struct GTSCache
{
    static constexpr uint32_t PageSize = 1024 * 1024;
    using Digest = std::array<uint64_t, 2>;

    struct Source
    {
        STDString Path;
        uint64_t Size;
        HashMap<uint32_t, Digest> Pages;

        Digest HashPage(void const* data, uint32_t index) const;
        void TrackPage(void const* data, uint32_t index);
    };

    struct Output
    {
        STDString Path;
        uint64_t Size;
    };

    Array<Source> Sources;
    Array<Output> Outputs;
    bool Complete{ true };

    void TrackGTS(STDString const& path, void const* data, uint64_t size);
    bool IsCurrent() const;
};

END_NS()

BEGIN_SE()

class VirtualTextureHelpers
{
public:
    void Load();

private:
    HashMap<FixedString, FixedString> gtsPaths_;
    HashMap<FixedString, Guid> gtsToGuid_;
    HashMap<FixedString, FixedString> mergedPaths_;
    vt::GTSCache cache_;
    std::mutex lock_;

    HashMap<FixedString, FixedString> CollectRemaps();
    bool NeedsRebuild(std::unordered_set<FixedString> const& newTileSets);
    void RebuildIfNecessary();
    void BindSEVirtualTextures();
};

END_SE()
