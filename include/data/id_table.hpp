#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "data/data_errors.hpp"

namespace ns_2f2d
{
    /**
     * Index of a record in an IdTable: dense, so the sim can store it in a plain array
     * slot and look the record up in O(1). Tag makes the ids of different tables distinct
     * types. A default Id is invalid.
     */
    template <typename Tag> struct Id
    {
            static constexpr std::uint32_t INVALID_INDEX = 0xffffffffU;

            std::uint32_t index = INVALID_INDEX;

            constexpr bool valid() const
            {
                return index != INVALID_INDEX;
            }

            constexpr explicit operator bool() const
            {
                return valid();
            }

            friend constexpr bool operator==(const Id& a, const Id& b)
            {
                return a.index == b.index;
            }

            friend constexpr bool operator!=(const Id& a, const Id& b)
            {
                return !(a == b);
            }
    };

    // Where a record came from, for error messages
    struct DataLocation
    {
            std::string file;
            std::string field;
    };

    /**
     * A reference from one record to another table's record. Parsed as the target's string
     * id; resolved to the Id when the Catalog links the tables (unknown names are errors).
     */
    template <typename Tag> struct Ref
    {
            std::string name;
            Id<Tag> id;
    };

    /**
     * The records of one table, indexed by Id and found by their string id.
     * Tag must define `using Record = ...;` (the parsed row) and
     * `static constexpr const char* NAME = "...";` (used in error messages).
     * Records are never removed one by one; a table is replaced whole.
     */
    template <typename Tag> class IdTable
    {
        public:

            using Record = typename Tag::Record;
            using IdType = Id<Tag>;

            // Returns an invalid Id (and adds nothing) if the name is already taken
            IdType add(std::string name, Record record, DataLocation location)
            {
                if (by_name.find(name) != by_name.end()) return IdType{};
                const auto index = static_cast<std::uint32_t>(records.size());
                by_name.emplace(name, index);
                names.push_back(std::move(name));
                locations.push_back(std::move(location));
                records.push_back(std::move(record));
                return IdType{index};
            }

            IdType find(std::string_view name) const
            {
                const auto it = by_name.find(name);
                return it == by_name.end() ? IdType{} : IdType{it->second};
            }

            bool contains(IdType id) const
            {
                return id.valid() && id.index < records.size();
            }

            // nullptr for an invalid or unknown id
            const Record* get(IdType id) const
            {
                return contains(id) ? &records[id.index] : nullptr;
            }

            Record* getMutable(IdType id)
            {
                return contains(id) ? &records[id.index] : nullptr;
            }

            std::string_view nameOf(IdType id) const
            {
                return contains(id) ? std::string_view(names[id.index]) : std::string_view();
            }

            const DataLocation& locationOf(IdType id) const
            {
                static const DataLocation NONE;
                return contains(id) ? locations[id.index] : NONE;
            }

            std::size_t size() const
            {
                return records.size();
            }

            bool empty() const
            {
                return records.empty();
            }

            const std::vector<Record>& all() const
            {
                return records;
            }

            // Id of record number i (0 .. size()-1), for loops over the whole table
            IdType idAt(std::size_t i) const
            {
                return IdType{static_cast<std::uint32_t>(i)};
            }

            /**
             * Hot reload: a copy of this table in which every name that `previous` knows keeps
             * its old index (so ids held by the running game stay valid) and new names follow.
             * Names that `previous` has but this table lost are added to `lost` (as errors at
             * their old location) and the result is empty.
             */
            IdTable stableAgainst(const IdTable& previous, DataErrors& lost) &&
            {
                bool lost_any = false;
                for (std::size_t i = 0; i < previous.size(); ++i)
                {
                    if (!by_name.count(previous.names[i]))
                    {
                        const DataLocation& where = previous.locations[i];
                        lost.add(where.file, where.field,
                                 std::string(Tag::NAME) + " id '" + previous.names[i] +
                                     "' was removed; restart the game to remove ids");
                        lost_any = true;
                    }
                }
                if (lost_any) return IdTable{};

                IdTable result;
                std::vector<bool> placed(records.size(), false);
                for (const std::string& name : previous.names)
                {
                    const std::uint32_t old_index = by_name.find(name)->second;
                    placed[old_index] = true;
                    result.add(name, std::move(records[old_index]), locations[old_index]);
                }
                for (std::size_t i = 0; i < records.size(); ++i)
                {
                    if (!placed[i]) result.add(names[i], std::move(records[i]), locations[i]);
                }
                return result;
            }

        private:

            std::vector<Record> records;
            std::vector<std::string> names;
            std::vector<DataLocation> locations;
            std::map<std::string, std::uint32_t, std::less<>> by_name;
    };
} // namespace ns_2f2d
