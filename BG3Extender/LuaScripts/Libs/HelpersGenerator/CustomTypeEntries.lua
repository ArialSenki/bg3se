---@diagnostic disable

return {
Ext_Types = {
    After = [[
--- @class GenerateIdeHelpersOptions
--- @field AddAliasEnums boolean Add the enums in alias format, for string comparison. Defaults to true.
--- @field UseBaseExtraData boolean Only include the base ExtraData keys/values in Shared, instead of grabbing whatever the current keys are in the mod environment.
--- @field GenerateExtraDataAsClass boolean Annotate ExtraData as a class, so it only has fields with no fixed/hardcoded values.

--- Generate an ExtIdeHelpers file
--- @param outputPath string? Optional path to save the generated helper file, relative to the `%LOCALAPPDATA%\Larian Studios\Baldur's Gate 3\Script Extender` folder
--- @param opts GenerateIdeHelpersOptions? The optional settings to use
--- @return string fileContents Returns the file contents, for use with Ext.IO.SaveFile
function Ext_Types.GenerateIdeHelpers(outputPath, opts) end
]]},

Ext_Json = {
    After = [[
--- @class JsonStringifyOptions
--- @field Beautify boolean Sorts the output table, and indents with tabs. Defaults to true.
--- @field StringifyInternalTypes boolean Defaults to false.
--- @field IterateUserdata boolean Defaults to false.
--- @field AvoidRecursion boolean Defaults to false.
--- @field MaxDepth integer Defaults to 64, the maximum value.
--- @field LimitDepth integer Defaults to -1 (off).
--- @field LimitArrayElements integer Defaults to -1 (off).]]
},

Ext_Utils = {
    After = [[
--- Prints the given values to the console and the log (defined in Lua, so the native pass misses it)
--- @param ... any
function Ext_Utils.Print(...) end
]]},

Ext_Vars = {
    After = [[
--- @class RegisterVariableOptions
--- @field Server boolean Variable is present on the server. Defaults to true.
--- @field Client boolean Variable is present on the client. Defaults to false.
--- @field WriteableOnServer boolean Defaults to true.
--- @field WriteableOnClient boolean Defaults to false.
--- @field Persistent boolean Saved in the savegame. Defaults to true.
--- @field SyncToClient boolean Server changes are sent to the client. Defaults to false.
--- @field SyncToServer boolean Client changes are sent to the server. Defaults to false.
--- @field SyncOnWrite boolean Sync right away instead of at the end of the tick. Defaults to false.
--- @field SyncOnTick boolean Defaults to true.
--- @field DontCache boolean Defaults to false.

--- @param name FixedString
--- @param opts RegisterVariableOptions?
function Ext_Vars.RegisterUserVariable(name, opts) end

--- @param moduleUuid Guid
--- @param name FixedString
--- @param opts RegisterVariableOptions?
function Ext_Vars.RegisterModVariable(moduleUuid, name, opts) end
]]},

ImguiHandle = {
    Replace = [[
--- @alias ImguiHandle ExtuiStyledRenderable
]]
},
}
