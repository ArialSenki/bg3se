-- Run on the server in a disposable session. Pass a loaded mod UUID as the
-- first argument, or run from a mod with ModuleUUID defined.
local mod = ... or ModuleUUID
assert(mod, "A loaded mod UUID is required")
local character = assert(_C(), "Load a party first")

local function check(holder, key, flush)
    assert(holder[key] == nil, "Use a fresh session")
    holder[key] = "last valid value"
    flush()
    -- This assignment should log one error without replacing the old value.
    holder[key] = function() end
    flush()
    assert(holder[key] == "last valid value", "Unsupported value erased a variable")
    holder[key] = nil
    flush()
    assert(holder[key] == nil, "Explicit nil did not clear the variable")
end

for _, direct in ipairs({false, true}) do
    local key = "BG3SE_Test_Var_" .. tostring(direct)
    local options = {Persistent = false, DontCache = direct}
    Ext.Vars.RegisterUserVariable(key, options)
    Ext.Vars.RegisterModVariable(mod, key, options)
    check(character.Vars, key, Ext.Vars.SyncUserVariables)
    check(assert(Ext.Vars.GetModVariables(mod)), key, Ext.Vars.SyncModVariables)
end
print("Variable regression checks passed")
