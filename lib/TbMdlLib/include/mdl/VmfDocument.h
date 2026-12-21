/*
 Copyright (C) 2026 ProtoAus

 This file is part of SourceBroom, a fork of TrenchBroom.

 SourceBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 SourceBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with SourceBroom. If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace tb::mdl
{

using VmfEntryId = size_t;

/** A complete lexical token, including quotes when quoted is true. */
struct VmfToken
{
  size_t offset;
  size_t length;
  bool quoted;
};

/** Entries remain in source order; repeated names are never collapsed. */
struct VmfEntry
{
  VmfToken key;
  std::optional<VmfToken> value;
  std::optional<VmfEntryId> parent;
  std::vector<VmfEntryId> children;

  /** End of the complete entry, immediately after its value or closing brace. */
  size_t end = 0;

  bool isBlock() const { return !value.has_value(); }
};

struct VmfValueEdit
{
  VmfEntryId entry;
  /** Exactly one raw quoted VMF value token, including the outer quotes. */
  std::string token;
};

/** Structural edits use IDs from this immutable document, never a reparsed output. */
struct VmfStructuralEdit
{
  enum class Type
  {
    Key,
    Remove,
    Append,
    AppendRoot
  };
  static constexpr VmfEntryId Root = std::numeric_limits<VmfEntryId>::max();
  Type type;
  /** AppendRoot requires Root; other operations use an immutable entry ID. */
  VmfEntryId entry;
  /** Key: quoted token; Remove: empty; Append/AppendRoot: complete entries. */
  std::string text;
};

/**
 * Lossless VMF syntax document. Does not validate geometry or game semantics.
 * Numeric spans survive copying/moving the document; returned views do not.
 */
class VmfDocument
{
private:
  std::string m_source;
  std::vector<VmfEntry> m_entries;
  std::vector<VmfEntryId> m_roots;
  // Only escaped names need owned decoding; ordinary keys borrow m_source.
  // Store no source views, so default document copy/move remains safe.
  std::map<VmfEntryId, std::string> m_decodedKeys;

  // Clipboard prototypes are addressable for subtree edits only. Never include
  // them in source(), entries(), roots(), or whole-document serialization.
  friend class VmfScene;
  static constexpr auto TemplateBase = std::numeric_limits<size_t>::max() / 2;
  std::string m_templateText;
  std::vector<VmfEntry> m_templateEntries;
  void appendTemplates(VmfDocument&& fragment);

  VmfDocument() = default;

public:
  /** Throws ParserException on malformed syntax, binary input, or excessive depth. */
  static VmfDocument parse(std::string source);
  /** Caller-supplied entry budget checked before each allocation. Bytes must also
   * be bounded by file readers before constructing the source string. */
  static VmfDocument parse(
    std::string source, size_t maxEntries, std::stop_token stopToken = {});

  const std::string& source() const;
  const std::vector<VmfEntry>& entries() const;
  /** Lookup by source or retained template identity. */
  const VmfEntry& entry(VmfEntryId id) const;
  const std::vector<VmfEntryId>& roots() const;

  std::string_view tokenText(const VmfToken& token) const;
  /** Removes outer quotes only; deliberately does not decode escape sequences. */
  std::string_view tokenContents(const VmfToken& token) const;

  /** Decodes only VMF's escaped quote/backslash, retaining case, unknown escapes
   * and repeated entries. Immutable view, invalidated by document assignment/move.
   * Throws std::out_of_range for a foreign entry ID. */
  std::string_view decodedKey(VmfEntryId entry) const;

  /**
   * Copies original bytes, replacing only explicitly selected value tokens.
   * Rejects invalid IDs, block targets, duplicate edits, and non-quoted replacements
   * with std::invalid_argument. Does not write files or change this document.
   */
  std::string serialize(
    std::span<const VmfValueEdit> edits = {},
    std::span<const VmfStructuralEdit> structuralEdits = {}) const;

  /** Copies one native entry without re-exporting its opaque/repeated contents.
   * Edits keep this document's IDs and must be inside the selected subtree. */
  std::string serializeEntry(
    VmfEntryId entry,
    std::span<const VmfValueEdit> edits = {},
    std::span<const VmfStructuralEdit> structuralEdits = {}) const;
};

} // namespace tb::mdl
