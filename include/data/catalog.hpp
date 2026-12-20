#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <typeindex>
#include <typeinfo>
#include <utility>
#include <vector>

#include "data/data_errors.hpp"
#include "data/id_table.hpp"
#include "data/record_reader.hpp"
#include "data/table_loader.hpp"
#include "logger/logger.hpp"

namespace ns_2f2d
{
    class Catalog;

    /**
     * Handed to a table's link step: gives read access to the tables being loaded (not the
     * live ones) and resolves references between them.
     */
    class LinkContext
    {
        public:

            template <typename Tag> const IdTable<Tag>& table() const;

            /**
             * Looks ref.name up in the Target table and stores the Id in ref.id. An unknown
             * name is an error at `where` (the referring record) plus `field_suffix`
             * (the JSON pointer of the field inside it, e.g. "/archetype").
             */
            template <typename Target>
            void resolve(Ref<Target>& ref, const DataLocation& where, std::string_view field_suffix,
                         DataErrors& errors) const
            {
                ref.id = table<Target>().find(ref.name);
                if (!ref.id.valid())
                {
                    errors.add(where.file, where.field + std::string(field_suffix),
                               "unknown " + std::string(Target::NAME) + " id '" + ref.name + "'");
                }
            }

        private:

            friend class Catalog;

            explicit LinkContext(const Catalog& owner) : catalog(&owner) {}

            const Catalog* catalog;
    };

    namespace detail
    {
        // One registered table, type-erased so the Catalog can hold tables of different types
        class TableBase
        {
            public:

                TableBase() = default;
                TableBase(const TableBase&) = delete;
                TableBase& operator=(const TableBase&) = delete;
                virtual ~TableBase() = default;

                virtual const std::string& folder() const = 0;
                virtual void stage(const std::filesystem::path& root, DataErrors& errors) = 0;
                virtual void link(const LinkContext& context, DataErrors& errors) = 0;
                virtual void commit() = 0;
                virtual void discard() = 0;
        };

        template <typename Tag> class TableHolder final : public TableBase
        {
            public:

                using Record = typename Tag::Record;
                using ParseFn = std::function<std::optional<Record>(RecordReader&)>;
                using LinkFn = std::function<void(IdTable<Tag>&, const LinkContext&, DataErrors&)>;

                TableHolder(std::string folder_name, ParseFn parse_fn, LinkFn link_fn)
                    : folder_path(std::move(folder_name)), parse(std::move(parse_fn)), link_step(std::move(link_fn))
                {
                }

                const std::string& folder() const override
                {
                    return folder_path;
                }

                void stage(const std::filesystem::path& root, DataErrors& errors) override
                {
                    IdTable<Tag> fresh;
                    const std::size_t before = errors.size();
                    loadTable<Tag>(root, folder_path, parse, fresh, errors);
                    // Only a clean parse can be compared with the live table: records that
                    // failed to parse would otherwise look like removed ids
                    if (errors.size() == before)
                        staged = std::move(fresh).stableAgainst(live, errors);
                    else
                        staged = std::move(fresh);
                }

                void link(const LinkContext& context, DataErrors& errors) override
                {
                    if (link_step) link_step(staged, context, errors);
                }

                void commit() override
                {
                    live = std::move(staged);
                    staged = IdTable<Tag>{};
                }

                void discard() override
                {
                    staged = IdTable<Tag>{};
                }

                IdTable<Tag> live;
                IdTable<Tag> staged;

            private:

                std::string folder_path;
                ParseFn parse;
                LinkFn link_step;
        };
    } // namespace detail

    /**
     * All data tables of the game. Register each table once (folder, parse function and
     * optional link step), then load():
     *
     *     catalog.addTable<ArchetypeTag>("archetypes", parseArchetype, linkArchetype);
     *     DataErrors errors;
     *     if (!catalog.load(data_root, errors)) errors.logAll();
     *
     * load() is all or nothing. Phase 1 parses every table into a staging copy; phase 2
     * links them (references between tables are resolved, unknown ones are errors); only if
     * there are no errors do the staging copies replace the live tables. A failed load keeps
     * the old data untouched, which is what makes hot reload safe. On a reload, ids that
     * already existed keep their index and new ones are appended; a removed id is an error
     * (so Ids held by the running game never dangle). generation() changes on every
     * successful load, so consumers can tell when to re-read.
     *
     * Single-threaded: call load() between sim ticks.
     */
    class Catalog
    {
        public:

            template <typename Tag>
            void addTable(std::string folder, typename detail::TableHolder<Tag>::ParseFn parse,
                          typename detail::TableHolder<Tag>::LinkFn link = {})
            {
                const std::type_index key(typeid(Tag));
                F2D_ASSERT(index_of.find(key) == index_of.end(), "Data table registered twice: " << Tag::NAME);
                index_of.emplace(key, tables.size());
                tables.push_back(
                    std::make_unique<detail::TableHolder<Tag>>(std::move(folder), std::move(parse), std::move(link)));
            }

            // Appends to `errors`; returns true if this call added none and the new data is live
            bool load(const std::filesystem::path& root, DataErrors& errors);

            // The live table
            template <typename Tag> const IdTable<Tag>& table() const
            {
                return holder<Tag>().live;
            }

            // 0 before the first successful load
            std::uint64_t generation() const
            {
                return load_count;
            }

            // Folders of all registered tables, relative to the data root (for FileWatcher)
            std::vector<std::string> folders() const;

        private:

            friend class LinkContext;

            template <typename Tag> detail::TableHolder<Tag>& holder() const
            {
                const auto it = index_of.find(std::type_index(typeid(Tag)));
                F2D_ASSERT(it != index_of.end(), "Data table not registered: " << Tag::NAME);
                return static_cast<detail::TableHolder<Tag>&>(*tables[it->second]);
            }

            std::vector<std::unique_ptr<detail::TableBase>> tables;
            std::map<std::type_index, std::size_t> index_of;
            std::uint64_t load_count = 0;
    };

    template <typename Tag> const IdTable<Tag>& LinkContext::table() const
    {
        return catalog->holder<Tag>().staged;
    }
} // namespace ns_2f2d
