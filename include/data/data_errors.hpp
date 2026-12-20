#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace ns_2f2d
{
    /**
     * One problem found in a data file: which file, which field inside it, and what is wrong.
     * file is relative to the data root ("archetypes/cats.json"); field is a JSON pointer
     * ("/3/hp", or "" for the whole file).
     */
    struct DataError
    {
            std::string file;
            std::string field;
            std::string message;
    };

    /**
     * Collects every problem of a load instead of stopping at the first, so one run of the
     * validator lists everything an author has to fix.
     */
    class DataErrors
    {
        public:

            void add(std::string file, std::string field, std::string message);

            bool empty() const
            {
                return errors.empty();
            }

            std::size_t size() const
            {
                return errors.size();
            }

            const std::vector<DataError>& items() const
            {
                return errors;
            }

            void clear()
            {
                errors.clear();
            }

            // "archetypes/cats.json:/3/hp: must be between 1 and 9999"
            static std::string format(const DataError& error);

            // One LOG_ERROR line per error
            void logAll() const;

        private:

            std::vector<DataError> errors;
    };
} // namespace ns_2f2d
