#include "data/table_loader.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <system_error>
#include <vector>

namespace ns_2f2d
{
    namespace
    {
        namespace fs = std::filesystem;

        std::vector<fs::path> listJsonFiles(const fs::path& dir)
        {
            std::vector<fs::path> files;
            std::error_code ec;
            fs::recursive_directory_iterator it(dir, ec);
            const fs::recursive_directory_iterator end;
            for (; !ec && it != end; it.increment(ec))
            {
                if (it->is_regular_file(ec) && it->path().extension() == ".json") files.push_back(it->path());
            }
            std::sort(files.begin(), files.end());
            return files;
        }

        // Forward slashes on every OS, so messages and tests read the same everywhere
        std::string displayName(const fs::path& file, const fs::path& root)
        {
            std::error_code ec;
            const fs::path relative = fs::relative(file, root, ec);
            return (ec || relative.empty() ? file : relative).generic_string();
        }

        void readFile(const fs::path& file, const std::string& name, DataErrors& errors, const RecordVisitor& visit)
        {
            std::ifstream stream(file, std::ios::binary);
            if (!stream)
            {
                errors.add(name, "", "cannot open file");
                return;
            }

            nlohmann::json document;
            try
            {
                document = nlohmann::json::parse(stream);
            }
            catch (const nlohmann::json::parse_error& e)
            {
                errors.add(name, "", e.what());
                return;
            }

            if (!document.is_array())
            {
                errors.add(name, "", "must be an array of records");
                return;
            }

            for (std::size_t i = 0; i < document.size(); ++i)
            {
                const std::string path = "/" + std::to_string(i);
                const std::size_t before = errors.size();
                RecordReader reader(document[i], name, path, errors);
                if (errors.size() != before) continue; // not an object
                const std::string id = reader.string("id");
                if (errors.size() != before) continue; // id missing or not a string
                if (id.empty())
                {
                    reader.fail("id", "must not be empty");
                    continue;
                }
                visit(reader, id, DataLocation{name, path});
            }
        }
    } // namespace

    void forEachRecord(const fs::path& root, const std::string& folder, DataErrors& errors, const RecordVisitor& visit)
    {
        const fs::path dir = root / folder;
        std::error_code ec;
        if (!fs::is_directory(dir, ec))
        {
            errors.add(folder, "", "data folder not found: " + dir.generic_string());
            return;
        }
        for (const fs::path& file : listJsonFiles(dir))
        {
            readFile(file, displayName(file, root), errors, visit);
        }
    }
} // namespace ns_2f2d
