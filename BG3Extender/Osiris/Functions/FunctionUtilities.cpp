#include <stdafx.h>
#include "FunctionLibrary.h"
#include <Extender/ScriptExtender.h>
#include <GameDefinitions/Symbols.h>
#include <Extender/Shared/ExtensionState.h>

namespace bg3se
{
    ecl::EoCClient * GetEoCClient()
    {
        auto clientPtr = GetStaticSymbols().ecl__EoCClient;
        if (clientPtr == nullptr || *clientPtr == nullptr) {
            return nullptr;
        } else {
            return *clientPtr;
        }
    }
    
    esv::EoCServer * GetEoCServer()
    {
        auto serverPtr = GetStaticSymbols().esv__EoCServer;
        if (serverPtr == nullptr || *serverPtr == nullptr) {
            return nullptr;
        } else {
            return *serverPtr;
        }
    }

    ModManager * GetModManagerServer()
    {
        auto server = GetEoCServer();
        if (server == nullptr) {
            return nullptr;
        } else {
            return &server->ModManager;
        }
    }

    FixedString NameGuidToFixedString(char const * nameGuid)
    {
        if (nameGuid == nullptr) {
            return FixedString{};
        }

        if (!Guid::Parse(nameGuid)) {
            OsiError("GUID (" << nameGuid << ") malformed!");
            return FixedString{};
        }

        auto nameLen = strlen(nameGuid);
        auto guid = nameGuid + nameLen - 36;

        return FixedString(std::string_view(guid, 36));
    }

    namespace esv
    {
        ecs::EntityWorld* GetEntityWorld()
        {
            auto server = GetEoCServer();
            if (server == nullptr) {
                OsiErrorS("EoCServer not available!");
                return nullptr;
            } else {
                return server->EntityWorld;
            }
        }
    }
}
