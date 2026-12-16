/*
 *    business grade graphic engine (bg2 engine)
 *    Copyright (C) 2026  Fernando Serrano Carpena
 *
 *    This program is free software: you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, either version 3 of the License, or
 *    (at your option) any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <bg2e/reflection/Registry.hpp>

namespace bg2e::reflection::detail {

template<class Path>
const PropertyInfo* resolveProperty(void* root, const TypeInfo& rootInfo,
    const Path& path, void*& owner, std::string* diagnostic = nullptr)
{
    owner = nullptr;
    auto reject = [diagnostic](const char* reason) -> const PropertyInfo*
    {
        if (diagnostic)
        {
            *diagnostic = reason;
        }
        return nullptr;
    };
    if (!root || path.empty() || path.size() > reflection::maxObjectDepth + 1)
    {
        return reject("invalid property path depth");
    }
    auto* current = root;
    const auto* info = &rootInfo;
    auto& registry = reflection::TypeRegistry::get();
    for (size_t i = 0; i < path.size(); ++i)
    {
        const auto& segment = path[i];
        if (!info || info->typeName != segment.ownerType)
        {
            return reject("reflected owner type changed");
        }
        const auto* property = info->property(segment.property);
        if (!property)
        {
            return reject("unknown property");
        }
        if (property->isReadOnly())
        {
            return reject("read-only property or parent");
        }
        if (i + 1 == path.size())
        {
            owner = current;
            return property;
        }
        if (property->type == PropertyType::Object && property->objectMutableGetter)
        {
            current = property->objectMutableGetter(current);
            info = registry.type(property->objectTypeName);
        }
        else if (property->type == PropertyType::PolymorphicObject &&
            property->polymorphicObjectMutableGetter && property->polymorphicTypeKey &&
            property->polymorphicTypeKey(current) == segment.subtypeKey)
        {
            current = property->polymorphicObjectMutableGetter(current);
            info = registry.type(property->polymorphicBaseTypeName);
            if (current && segment.subtypeObject)
            {
                const auto* subtype = registry.subtype(property->polymorphicBaseTypeName, segment.subtypeKey);
                current = registry.subtypeObject(property->polymorphicBaseTypeName, segment.subtypeKey, current);
                info = subtype ? registry.type(subtype->typeName) : nullptr;
            }
        }
        else
        {
            return reject("invalid object path or changed subtype");
        }
        if (!current)
        {
            return reject("missing nested object");
        }
    }
    return nullptr;
}

}
