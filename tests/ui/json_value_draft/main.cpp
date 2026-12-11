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

#include <bg2e/ui/JsonValueEditor.hpp>

#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace bg2e;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

void testDraftIsolation()
{
    auto shared = json::JSON(json::JsonList{json::JSON(false), json::JSON(17.25f)});
    auto source = json::JSON(json::JsonObject{{"left", shared}, {"right", shared}});
    ui::JsonValueDraft draft(source);
    require(draft.setValue({"left", std::size_t{0}}, json::JSON(true)), "Could not edit nested value");
    require(!shared->listValue().at(0)->boolValue(), "Nested edit leaked into input");

    shared->listValue().at(1)->setValue(99.0f);
    const auto output = draft.value();
    require(output->objectValue("left").listValue().at(0)->boolValue() &&
        !output->objectValue("right").listValue().at(0)->boolValue() &&
        output->objectValue("right").listValue().at(1)->numberValue() == 17.25f,
        "Input aliases or later input changes leaked into the draft");
    output->objectValue("left").listValue().clear();
    require(draft.value()->objectValue("left").listValue().size() == 2, "Submission snapshot aliases the draft");

    const auto replacement = json::JSON(json::JsonObject{{"key", json::JSON("original")}});
    require(draft.setValue({"right"}, replacement), "Could not replace a container");
    replacement->objectValue("key").setValue("mutated");
    require(draft.value()->objectValue("right").objectValue("key").stringValue() == "original",
        "Replacement value was not copied");
}

void testStructuralEdits()
{
    ui::JsonValueDraft draft(nullptr);
    require(draft.value()->isNull(), "An absent source should open as JSON null");
    require(draft.setValue({}, json::JSON(json::JsonObject{})), "Could not change the root type to object");
    require(draft.insertMember({}, "items") && draft.insertMember({}, "reserved") &&
        !draft.insertMember({}, "items") && !draft.renameMember({}, "items", "reserved"),
        "Object editing allowed duplicate keys");
    const auto newMember = draft.value();
    require(newMember->objectValue("reserved").isString() &&
        newMember->objectValue("reserved").stringValue().empty(), "New object members should be empty strings");
    require(draft.renameMember({}, "items", "") && draft.setValue({""}, json::JSON(json::JsonList{})),
        "An empty key or a nested type change was rejected");
    require(draft.insertElement({""}, 0) && draft.insertElement({""}, 0) &&
        !draft.insertElement({""}, 3), "Array insertion did not honor its index");
    require(draft.setValue({"", std::size_t{0}}, json::JSON(std::string("first\0line", 10))) &&
        draft.setValue({"", std::size_t{1}}, json::JSON(false)), "Could not set array elements");
    auto value = draft.value();
    require(value->objectValue("").listValue().at(0)->stringValue() == std::string("first\0line", 10) &&
        !value->objectValue("").listValue().at(1)->boolValue(), "Array element types or positions changed");

    require(draft.remove({"", std::size_t{0}}) && draft.remove({"reserved"}) && !draft.remove({"missing"}),
        "Could not remove array elements and object members");
    require(draft.value()->objectValue("").listValue().size() == 1, "Array removal did not shift elements");
    require(!draft.remove({}) && !draft.setValue({"missing"}, json::JSON(false)),
        "Invalid edit paths were accepted");
    require(draft.setValue({}, json::JSON(json::JsonList{})) && draft.insertElement({}, 0) &&
        draft.value()->listValue().at(0)->isString(), "The first array element should be a string");
    require(draft.setValue({std::size_t{0}}, json::JSON(42.0f)) && draft.insertElement({}, 1),
        "Could not append an array element");
    const auto newElement = draft.value()->listValue().at(1);
    require(newElement->isNumber() && newElement->numberValue() == 0.0f,
        "An appended element should inherit the last element's type without copying its value");
    require(draft.setValue({}, json::JSON(0.0f)) && draft.value()->numberValue() == 0.0f,
        "Could not set a root number");
    require(draft.setValue({}, json::JSON(false)) && draft.value()->isBool() && !draft.value()->boolValue(),
        "Could not set a root boolean");
    require(draft.setValue({}, json::JSON("root")) && draft.value()->stringValue() == "root" &&
        draft.setValue({}, nullptr) && draft.value()->isNull(), "Could not set a root string or null");
}

void testInvalidValues()
{
    ui::JsonValueDraft draft(json::JSON(1.0f));
    bool rejectedNonfinite = false;
    try
    {
        draft.setValue({}, json::JSON(std::numeric_limits<float>::infinity()));
    }
    catch (const std::invalid_argument&)
    {
        rejectedNonfinite = true;
    }
    require(rejectedNonfinite && draft.value()->numberValue() == 1.0f, "Nonfinite input changed the draft");

    auto circular = json::JSON(json::JsonList{});
    circular->listValue().push_back(circular);
    bool rejectedCycle = false;
    try
    {
        draft.setValue({}, circular);
    }
    catch (const std::invalid_argument&)
    {
        rejectedCycle = true;
    }
    circular->listValue().clear();
    require(rejectedCycle && draft.value()->numberValue() == 1.0f, "Cyclic input changed the draft");
}

}

int main()
{
    try
    {
        testDraftIsolation();
        testStructuralEdits();
        testInvalidValues();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
