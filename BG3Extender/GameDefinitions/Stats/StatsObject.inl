#include <GameDefinitions/Stats/Stats.h>
#include <GameDefinitions/Stats/Cache.h>

BEGIN_NS(stats)

std::optional<STDString> ConditionId::Get() const
{
    if (Id < 0) return {};
    auto stats = GetStaticSymbols().GetStats();
    if (!stats) return {};
    return stats->GetConditions(Id);
}

Array<Functor*> FunctorGroup::GetFunctors() const
{
    return Functors->Values;
}

std::optional<FixedString> Object::GetFixedStringValue(StatModifierCache const& attribute) const
{
    auto index = IndexedProperties[attribute.Index];
    
    switch (attribute.Type) {
    case RPGEnumerationType::FixedString:
    {
        return GetStaticSymbols().GetStats()->GetFixedString(index);
    }

    case RPGEnumerationType::Enumeration:
    {
        if (index >= 0 && index < (int32_t)attribute.Enum->Labels.size()) {
            auto const& enumLabel = attribute.Enum->Labels[index];
            if (enumLabel) {
                return enumLabel;
            }
        }

        break;
    }

    case RPGEnumerationType::AIFlags:
    {
        return AIFlags;
    }
    }

    return {};
}

std::optional<FixedString> Object::GetFixedString(FixedString const& attributeName) const
{
    auto attrInfo = gStatStructureCache.GetCachedAttribute(ModifierListIndex, attributeName);
    if (attrInfo == nullptr) {
        return {};
    }

    return GetFixedStringValue(*attrInfo);
}

std::optional<int> Object::GetInt(StatModifierCache const& attribute) const
{
    if (attribute.Type == RPGEnumerationType::Int
        || attribute.Type == RPGEnumerationType::Enumeration) {
        return IndexedProperties[attribute.Index];
    } else {
        return {};
    }
}

std::optional<float> Object::GetFloat(StatModifierCache const& attribute) const
{
    auto index = IndexedProperties[attribute.Index];
    if (attribute.Type == RPGEnumerationType::Float) {
        return GetStaticSymbols().GetStats()->GetFloat(index);
    }

    return {};
}

std::optional<int64_t> Object::GetInt64(StatModifierCache const& attribute) const
{
    auto index = IndexedProperties[attribute.Index];
    if (attribute.Type == RPGEnumerationType::Flags) {
        return GetStaticSymbols().GetStats()->GetInt64(index);
    }

    return {};
}

std::optional<Guid> Object::GetGuid(StatModifierCache const& attribute) const
{
    auto index = IndexedProperties[attribute.Index];
    if (attribute.Type == RPGEnumerationType::GUID) {
        return GetStaticSymbols().GetStats()->GetGuid(index);
    }

    return {};
}

std::optional<TranslatedString> Object::GetTranslatedString(StatModifierCache const& attribute) const
{
    auto index = IndexedProperties[attribute.Index];
    if (attribute.Type == RPGEnumerationType::TranslatedString) {
        return GetStaticSymbols().GetStats()->GetTranslatedString(index);
    }

    return {};
}

std::optional<Array<FixedString>> Object::GetFlags(StatModifierCache const& attribute) const
{
    if (attribute.Type != RPGEnumerationType::Flags) {
        return {};
    }

    uint64_t unlabeled;
    return GetFlagLabels(attribute, unlabeled);
}

Array<FixedString> Object::GetFlagLabels(StatModifierCache const& attribute, uint64_t& unlabeled) const
{
    unlabeled = (uint64_t)GetInt64(attribute).value_or(0);
    Array<FixedString> flagSet;
    flagSet.reserve(std::popcount(unlabeled));
    auto const& labels = attribute.Enum->Labels;
    for (uint32_t i = 1; unlabeled && i < labels.size(); i++) {
        auto bit = 1ull << (i - 1);
        if ((unlabeled & bit) && labels[i]) {
            flagSet.push_back(labels[i]);
            unlabeled &= ~bit;
        }
    }

    return flagSet;
}

std::optional<Array<FunctorGroup> const*> Object::GetFunctors(StatModifierCache const& attribute) const
{
    if (attribute.Type != RPGEnumerationType::StatsFunctors) {
        return {};
    }

    auto functors = Functors.try_get(attribute.Name);
    if (functors) {
        return functors;
    } else {
        return {};
    }
}

std::optional<Array<FunctorGroup>*> Object::GetFunctors(StatModifierCache const& attribute)
{
    if (attribute.Type != RPGEnumerationType::StatsFunctors) {
        return {};
    }

    auto functors = Functors.try_get(attribute.Name);
    if (functors) {
        return functors;
    } else {
        return {};
    }
}

std::optional<Array<Object::RollCondition> const*> Object::GetRollConditions(StatModifierCache const& attribute) const
{
    if (attribute.Type != RPGEnumerationType::RollConditions) {
        return {};
    }

    return RollConditions.try_get(attribute.Name);
}

std::optional<Array<Object::RollCondition>*> Object::GetRollConditions(StatModifierCache const& attribute)
{
    if (attribute.Type != RPGEnumerationType::RollConditions) {
        return {};
    }

    return RollConditions.try_get(attribute.Name);
}

std::optional<STDString> Object::GetConditions(StatModifierCache const& attribute) const
{
    if (attribute.Type != RPGEnumerationType::Conditions) {
        return {};
    }

    auto index = IndexedProperties[attribute.Index];
    return GetStaticSymbols().GetStats()->GetConditions(index);
}

void Object::SetString(int attributeIndex, FixedString const& value)
{
    auto poolIdx = GetStaticSymbols().GetStats()->CreatePooledFixedString(value);
    IndexedProperties[attributeIndex] = poolIdx;
}

bool Object::SetString(StatModifierCache const& attribute, const char * value)
{
    auto stats = GetStaticSymbols().GetStats();

    switch (attribute.Type) {
    case RPGEnumerationType::GUID:
    {
        auto guid = Guid::ParseGuidString(value);
        if (!guid) {
            OsiError("Couldn't set " << Name << "." << attribute.Name << ": Value (\"" << value << "\") is not a valid GUID");
            return false;
        }

        SetGuid(attribute.Index, guid);
        break;
    }
    
    case RPGEnumerationType::Conditions:
    {
        auto index = stats->GetOrCreateConditions(value);
        IndexedProperties[attribute.Index] = index;
        break;
    }
    
    case RPGEnumerationType::TranslatedString:
    {
        SetTranslatedString(attribute.Index, TranslatedString::FromString(value));
        break;
    }
    
    case RPGEnumerationType::RollConditions:
    {
        if (*value) {
            auto index = stats->GetOrCreateConditions(value);
            if (index >= 0) {
                RollCondition cond;
                cond.Name = GFS.strDefault;
                cond.Conditions.Id = index;
                Array<RollCondition> conditions;
                conditions.push_back(cond);
                SetRollConditions(attribute, conditions);
            } else {
                SetRollConditions(attribute, {});
            }
        } else {
            SetRollConditions(attribute, {});
        }
        break;
    }

    default:
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to string value: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    return true;
}

bool Object::SetFixedString(StatModifierCache const& attribute, FixedString const& value)
{
    switch (attribute.Type) {
    case RPGEnumerationType::AIFlags:
    {
        AIFlags = value;
        break;
    }
    
    case RPGEnumerationType::FixedString:
    {
        SetString(attribute.Index, value);
        break;
    }

    case RPGEnumerationType::Enumeration:
    case RPGEnumerationType::Flags:
    {
        auto enumIndex = attribute.Enum->LabelToIndex.try_get(value);
        if (enumIndex) {
            if (attribute.Type == RPGEnumerationType::Flags) {
                SetInt64Flags(attribute.Index, *enumIndex ? (1ll << (*enumIndex - 1)) : 0);
            } else {
                IndexedProperties[attribute.Index] = (int32_t)*enumIndex;
            }
        } else {
            OsiError("Couldn't set " << Name << "." << attribute.Name << ": Value (\"" << value << "\") is not a valid enum label");
            return false;
        }
        break;
    }

    default:
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to FixedString value: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    return true;
}

bool Object::SetInt(StatModifierCache const& attribute, int64_t value)
{
    if (attribute.Type == RPGEnumerationType::Int) {
        IndexedProperties[attribute.Index] = (int32_t)value;
    } else if (attribute.Type == RPGEnumerationType::Enumeration) {
        if (value >= 0 && value < (int)attribute.Enum->Labels.size()) {
            IndexedProperties[attribute.Index] = (int32_t)value;
        } else {
            OsiError("Couldn't set " << Name << "." << attribute.Name << ": Enum index (\"" << value << "\") out of range");
            return false;
        }
    } else if (attribute.Type == RPGEnumerationType::Flags) {
        SetInt64Flags(attribute.Index, value);
    } else {
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to integer value: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    return true;
}

void Object::SetFloat(int attributeIndex, std::optional<float> value)
{
    if (value) {
        IndexedProperties[attributeIndex] = GetStaticSymbols().GetStats()->CreatePooledFloat(*value);
    } else {
        IndexedProperties[attributeIndex] = -1;
    }
}

bool Object::SetFloat(StatModifierCache const& attribute, std::optional<float> value)
{
    if (attribute.Type == RPGEnumerationType::Float) {
        SetFloat(attribute.Index, value);
    } else {
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to float value: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    return true;
}

void Object::SetInt64Flags(int attributeIndex, int64_t value)
{
    IndexedProperties[attributeIndex] = GetStaticSymbols().GetStats()->CreatePooledInt64(value);
}

bool Object::SetInt64(StatModifierCache const& attribute, int64_t value)
{
    if (attribute.Type == RPGEnumerationType::Flags) {
        SetInt64Flags(attribute.Index, value);
    } else {
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to int64 value: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    return true;
}

void Object::SetGuid(int attributeIndex, std::optional<Guid> value)
{
    if (value) {
        IndexedProperties[attributeIndex] = GetStaticSymbols().GetStats()->CreatePooledGuid(*value);
    } else {
        IndexedProperties[attributeIndex] = -1;
    }
}

bool Object::SetGuid(StatModifierCache const& attribute, std::optional<Guid> value)
{
    if (attribute.Type == RPGEnumerationType::GUID) {
        SetGuid(attribute.Index, value);
    } else {
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to GUID value: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    return true;
}

void Object::SetTranslatedString(int attributeIndex, std::optional<TranslatedString> value)
{
    if (value) {
        IndexedProperties[attributeIndex] = GetStaticSymbols().GetStats()->CreatePooledTranslatedString(*value);
    } else {
        IndexedProperties[attributeIndex] = -1;
    }
}

bool Object::SetTranslatedString(StatModifierCache const& attribute, std::optional<TranslatedString> value)
{
    if (attribute.Type == RPGEnumerationType::TranslatedString) {
        SetTranslatedString(attribute.Index, value);
    } else {
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to TranslatedString value: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    return true;
}

bool Object::SetFlags(StatModifierCache const& attribute, Array<FixedString> const& value)
{
    return SetFlagLabels(attribute, value, 0);
}

bool Object::SetFlagLabels(StatModifierCache const& attribute, Array<FixedString> const& value, uint64_t unlabeled)
{
    if (attribute.Type != RPGEnumerationType::Flags) {
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to flag array: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    auto flags = unlabeled;
    for (auto const& flag : value) {
        auto flagValue = attribute.Enum->LabelToIndex.try_get(flag);
        if (!flagValue) {
            OsiError("Couldn't set " << Name << "." << attribute.Name << ": Value (\"" << flag << "\") is not a valid enum label");
            return false;
        }

        if (*flagValue) {
            flags |= (1ull << (*flagValue - 1));
        }
    }

    SetInt64Flags(attribute.Index, (int64_t)flags);
    return true;
}

bool Object::SetFunctors(StatModifierCache const& attribute, std::optional<Array<FunctorGroup>> const& value)
{
    if (attribute.Type != RPGEnumerationType::StatsFunctors) {
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to stats functors: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    OsiErrorS("Temporarily disabled until functors are mapped");
    return false;
    if (value) {
        Functors.set(attribute.Name, *value);
    } else {
        // FIXME - clearing stats functors not implemented!
    }
    return true;
}

bool Object::SetRollConditions(StatModifierCache const& attribute, std::optional<Array<RollCondition>> const& value)
{
    if (attribute.Type != RPGEnumerationType::RollConditions) {
        OsiError("Couldn't set " << Name << "." << attribute.Name << " to roll conditions: Inappropriate type: " << attribute.TypeName);
        return false;
    }

    if (value) {
        RollConditions.set(attribute.Name, *value);
    } else {
        RollConditions.remove(attribute.Name);
    }

    return true;
}

// FIXME - ExtraProperties, ComboCategory

bool Object::CopyFrom(Object* source)
{
    if (ModifierListIndex != source->ModifierListIndex) {
        auto stats = GetStaticSymbols().GetStats();
        auto objModifier = stats->ModifierLists.GetByHandle(ModifierListIndex);
        auto copyModifier = stats->ModifierLists.GetByHandle(source->ModifierListIndex);
        OsiError("Cannot copy stats from object '" << source->Name << "' (a " << (copyModifier ? copyModifier->Name.GetString() : "(Unknown)")
            << ") to an object of type " << (objModifier ? objModifier->Name.GetString() : "(Unknown)"));
        return false;
    }

    if (IndexedProperties.size() != source->IndexedProperties.size()) {
        OsiError("Cannot copy stats from '" << source->Name << "' to '" << Name << "': different attribute counts");
        return false;
    }

    AIFlags = source->AIFlags;

    for (uint32_t i = 0; i < IndexedProperties.size(); i++) {
        IndexedProperties[i] = source->IndexedProperties[i];
    }

    for (auto const& prop : source->Functors) {
        // TODO - is reusing property list objects allowed?
        Functors.set(prop.Key(), prop.Value());
    }

    for (auto const& cond : source->RollConditions) {
        // TODO - is reusing condition objects allowed?
        RollConditions.set(cond.Key(), cond.Value());
    }

    Requirements = source->Requirements;
    ComboProperties = source->ComboProperties;
    ComboCategories = source->ComboCategories;
    return true;
}

END_NS()
