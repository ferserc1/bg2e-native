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

#include <bg2e/json/JsonNode.hpp>

#include <functional>
#include <span>
#include <variant>

namespace bg2e::ui {

// Paths start at the draft root. Strings address members and indices address
// array elements. Input values and returned snapshots are deep copies.
class BG2E_API JsonValueDraft {
  public:
    using Path = std::vector<std::variant<std::string, std::size_t>>;

    explicit JsonValueDraft(const std::shared_ptr<const json::JsonNode>& value);
    JsonValueDraft(const JsonValueDraft&) = delete;
    JsonValueDraft& operator=(const JsonValueDraft&) = delete;

    std::shared_ptr<json::JsonNode> value() const;
    bool setValue(const Path& path, const std::shared_ptr<const json::JsonNode>& value);
    bool insertMember(const Path& object, const std::string& key);
    bool renameMember(const Path& object, const std::string& from, const std::string& to);
    bool insertElement(const Path& array, std::size_t index);
    bool remove(const Path& path);

  private:
    friend class JsonValueEditor;

    std::shared_ptr<json::JsonNode>* slot(std::span<const Path::value_type> path);
    std::shared_ptr<json::JsonNode> _root;
};

class BG2E_API JsonValueEditor {
  public:
    // The host receives a complete, detached value. Throw to keep the draft
    // open with an error message. Returning successfully closes the editor.
    using Submit = std::function<void(std::shared_ptr<json::JsonNode>)>;

    JsonValueEditor();
    ~JsonValueEditor();
    JsonValueEditor(const JsonValueEditor&) = delete;
    JsonValueEditor& operator=(const JsonValueEditor&) = delete;

    void setTitle(const std::string& title);
    bool isOpen() const;

    void open(const std::shared_ptr<const json::JsonNode>& value, Submit submit);
    void close();
    void draw();

  private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

}
