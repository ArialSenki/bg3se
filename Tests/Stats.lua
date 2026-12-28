-- Run once after stats load in a disposable single-player test session.
-- The first three Create calls should log errors. No existing stat is edited.
local stats = Ext.Stats
local spell = assert(stats.GetStats("SpellData")[1], "No spell data")
local status = assert(stats.GetStats("StatusData")[1], "No status data")
local name = "BG3SE_Test_StatCreation"
local missing = name .. "_Missing"
assert(stats.Get(name) == nil and stats.Get(missing) == nil, "Start a fresh session")

for _, template in ipairs({missing, name, status}) do
    assert(stats.Create(name, "SpellData", template) == nil)
    assert(stats.Get(name) == nil, "Failed creation reserved the stat name")
end

local object = assert(stats.Create(name, "SpellData", spell))
assert(object.SpellType == stats.Get(spell).SpellType)
local condition = "IsCharacter()"
local roll = "Attack(AttackType.MeleeWeaponAttack)"
object.TargetConditions = condition
object.SpellRoll = roll
assert(object.TargetConditions == condition)
assert(object.SpellRoll.Default == roll)
object.SpellRoll = ""
assert(object.SpellRoll == nil, "Empty string left the old roll active")
object.SpellRoll = {Default = roll, Other = condition}
assert(object.SpellRoll.Default == roll and object.SpellRoll.Other == condition)
object.SpellRoll = nil
assert(object.SpellRoll == nil)
object.TargetConditions = ""
assert(object.TargetConditions == "")
print("Stats regression checks passed")
