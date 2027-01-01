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

#include <bg2e/ui/LabelGenerator.hpp>

namespace bg2e::ui {

LabelGenerator::LabelGenerator(const std::string& prefix)
    : _prefix(prefix)
{
}

std::string LabelGenerator::operator()(const std::string& text)
{
    return text + "##" + _prefix + "-ctrl_" + std::to_string(++_counter);
}

std::string LabelGenerator::operator()(const std::string& text, const std::string& key) const
{
    return text + "###" + _prefix + "-key_" + key;
}

void LabelGenerator::reset()
{
    _counter = 0;
}

}
