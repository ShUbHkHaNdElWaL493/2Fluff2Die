#pragma once

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "data/catalog.hpp"
#include "data/id_table.hpp"
#include "data/record_reader.hpp"

namespace f2d_test
{
    // A fresh, empty folder named after the running test (ctest runs each test in its own
    // process, so names never collide); removed again on destruction
    class TempDir
    {
        public:

            TempDir()
            {
                const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
                dir = std::filesystem::temp_directory_path() /
                      (std::string("f2d_data_") + info->test_suite_name() + "_" + info->name());
                std::error_code ec;
                std::filesystem::remove_all(dir, ec);
                std::filesystem::create_directories(dir);
            }

            TempDir(const TempDir&) = delete;
            TempDir& operator=(const TempDir&) = delete;

            ~TempDir()
            {
                std::error_code ec;
                std::filesystem::remove_all(dir, ec);
            }

            const std::filesystem::path& path() const
            {
                return dir;
            }

            // Writes text to a file under the folder (parent folders are created)
            std::filesystem::path write(const std::string& relative, const std::string& text) const
            {
                const std::filesystem::path file = dir / relative;
                std::filesystem::create_directories(file.parent_path());
                std::ofstream out(file, std::ios::binary | std::ios::trunc);
                out << text;
                return file;
            }

        private:

            std::filesystem::path dir;
    };

    // Two small test schemas: baskets refer to fruits
    struct FruitTag
    {
            struct Record
            {
                    int sweetness = 0;
            };
            static constexpr const char* NAME = "fruit";
    };

    struct BasketTag
    {
            struct Record
            {
                    ns_2f2d::Ref<FruitTag> fruit;
                    int count = 0;
            };
            static constexpr const char* NAME = "basket";
    };

    inline std::optional<FruitTag::Record> parseFruit(ns_2f2d::RecordReader& reader)
    {
        FruitTag::Record record;
        record.sweetness = static_cast<int>(reader.integer("sweetness", 0, 10));
        return record;
    }

    inline std::optional<BasketTag::Record> parseBasket(ns_2f2d::RecordReader& reader)
    {
        BasketTag::Record record;
        record.fruit.name = reader.string("fruit");
        record.count = static_cast<int>(reader.integer("count", 1, 100, 1));
        return record;
    }

    inline void linkBaskets(ns_2f2d::IdTable<BasketTag>& baskets, const ns_2f2d::LinkContext& context,
                            ns_2f2d::DataErrors& errors)
    {
        for (std::size_t i = 0; i < baskets.size(); ++i)
        {
            const auto id = baskets.idAt(i);
            context.resolve(baskets.getMutable(id)->fruit, baskets.locationOf(id), "/fruit", errors);
        }
    }
} // namespace f2d_test
