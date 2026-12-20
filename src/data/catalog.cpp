#include "data/catalog.hpp"

namespace ns_2f2d
{
    bool Catalog::load(const std::filesystem::path& root, DataErrors& errors)
    {
        const std::size_t before = errors.size();

        for (auto& table : tables)
        {
            table->discard();
        }
        for (auto& table : tables)
        {
            table->stage(root, errors);
        }
        if (errors.size() == before)
        {
            const LinkContext context(*this);
            for (auto& table : tables)
            {
                table->link(context, errors);
            }
        }

        if (errors.size() != before)
        {
            for (auto& table : tables)
            {
                table->discard();
            }
            return false;
        }

        for (auto& table : tables)
        {
            table->commit();
        }
        ++load_count;
        return true;
    }

    std::vector<std::string> Catalog::folders() const
    {
        std::vector<std::string> result;
        result.reserve(tables.size());
        for (const auto& table : tables)
        {
            result.push_back(table->folder());
        }
        return result;
    }
} // namespace ns_2f2d
