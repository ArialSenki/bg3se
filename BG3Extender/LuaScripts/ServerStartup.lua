Ext.Utils.Include(nil, "builtin://Startup.lua")
Ext.Utils.Include(nil, "builtin://BuiltinLibraryServer.lua")
-- The IDE helpers generator (Libs/IdeHelpersGenerator.lua and Libs/HelpersGenerator/*) is large and only
-- needed when a mod author asks for the helpers, so it is loaded on the first call instead of on every reset.
local _GenerateIdeHelpers = nil
Ext.Types.GenerateIdeHelpers = function (outputPath, opts)
    if _GenerateIdeHelpers == nil then
        _GenerateIdeHelpers = Ext.Utils.Include(nil, "builtin://Libs/IdeHelpersGenerator.lua")
        if type(_GenerateIdeHelpers) ~= "function" then
            _GenerateIdeHelpers = nil
            error("The IDE helpers generator failed to load (see the errors above)")
        end
    end
    return _GenerateIdeHelpers(outputPath, opts)
end
