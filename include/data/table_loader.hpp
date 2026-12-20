#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "data/data_errors.hpp"
#include "data/id_table.hpp"
#include "data/record_reader.hpp"

namespace ns_2f2d
{
    /**
     * Reads every *.json file under root/folder (sorted by path, so loads are deterministic).
     * Each file must be an array of objects, each with a non-empty string "id". Calls
     * visit(reader, id, location) for every such record; reader has already consumed "id".
     * File-level problems (folder missing, unreadable file, JSON syntax error with its line
     * and column, top level not an array, record not an object, id missing or empty) go to
     * errors, and the record is skipped. File names in errors are relative to root.
     */
    using RecordVisitor = std::function<void(RecordReader& reader, const std::string& id, const DataLocation& where)>;

    void forEachRecord(const std::filesystem::path& root, const std::string& folder, DataErrors& errors,
                       const RecordVisitor& visit);

    /**
     * Fills `table` from the folder. parse reads one record's fields and returns it, or
     * nullopt after reporting (via the reader) what is wrong. Unknown keys are errors, and a
     * record with any error is left out. Duplicate ids name the first definition.
     */
    template <typename Tag>
    void loadTable(const std::filesystem::path& root, const std::string& folder,
                   const std::function<std::optional<typename Tag::Record>(RecordReader&)>& parse, IdTable<Tag>& table,
                   DataErrors& errors)
    {
        forEachRecord(root, folder, errors,
                      [&](RecordReader& reader, const std::string& id, const DataLocation& where)
                      {
                          const Id<Tag> existing = table.find(id);
                          if (existing.valid())
                          {
                              const DataLocation& first = table.locationOf(existing);
                              errors.add(where.file, where.field + "/id",
                                         "duplicate " + std::string(Tag::NAME) + " id '" + id + "' (first defined in " +
                                             first.file + ":" + first.field + ")");
                              return;
                          }
                          const std::size_t before = errors.size();
                          std::optional<typename Tag::Record> record = parse(reader);
                          reader.finish();
                          if (record && errors.size() == before) table.add(id, std::move(*record), where);
                      });
    }
} // namespace ns_2f2d
