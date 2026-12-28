#pragma once

#include <GameDefinitions/Base/Base.h>
#include <GameDefinitions/Resources.h>
#include <mutex>

BEGIN_SE()

class VirtualTextureHelpers
{
public:
    void Load();

private:
    HashMap<FixedString, FixedString> gtsPaths_;
    HashMap<FixedString, Guid> gtsToGuid_;
    HashMap<FixedString, FixedString> mergedPaths_;
    std::mutex lock_;

    HashMap<FixedString, FixedString> CollectRemaps();
    bool NeedsRebuild(std::unordered_set<FixedString> const& newTileSets);
    void RebuildIfNecessary();
    void BindSEVirtualTextures();
};

END_SE()
